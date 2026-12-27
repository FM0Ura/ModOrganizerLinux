//! Layers: directory fds of the real directories that feed a mount root, and skip rules.

use crate::mapping::RootSpec;
use crate::name::{Key, fold, fold_path};
use parking_lot::Mutex;
use rustix::fs::{CWD, Mode, OFlags, openat};
use std::collections::{BTreeSet, HashMap};
use std::ffi::{OsStr, OsString};
use std::io;
use std::os::fd::OwnedFd;
use std::os::unix::ffi::OsStrExt;
use std::path::{Path, PathBuf};
use std::sync::Arc;

/// Index into `Layers::list`; 0 is the original layer (the content under the mountpoint).
pub type LayerId = usize;

/// What a layer is across updates: its `source` and its (folded) target. A source mapped to
/// two destinations is two places.
pub type Place = (PathBuf, Key);
pub type Places = BTreeSet<Place>;

pub struct Layer {
    pub id: LayerId,
    /// `O_RDONLY | O_DIRECTORY | O_CLOEXEC`. For file mappings this is the parent directory.
    pub dir: OwnedFd,
    /// File mapping: name of the file inside `dir`.
    pub file: Option<OsString>,
    /// Placement inside the root (empty for the original layer).
    pub target: PathBuf,
    /// Creations land here. Set on the original layer of a root with only file mappings.
    pub create: bool,
    pub original: bool,
    pub source: PathBuf,
}

impl Layer {
    /// An original layer whose files are never deleted or renamed: deletions only mask,
    /// renames copy to the create layer. In a root with only file mappings the original is
    /// writable instead, like a mod layer that is also the create layer (as USVFS does).
    pub fn protected(&self) -> bool {
        self.original && !self.create
    }

    pub fn place(&self) -> Place {
        (self.source.clone(), fold_path(&self.target))
    }

    /// The real path of the entry `rel` of this layer.
    pub fn real_path(&self, rel: &Path) -> PathBuf {
        match self.file {
            Some(_) => self.source.clone(),
            None => self.source.join(rel),
        }
    }

    /// Path relative to the layer fd of the entry this layer has for the real path `real`.
    pub fn rel_of(&self, real: &Path) -> Option<PathBuf> {
        // Asked of every layer for each change: the lengths rule out most of them.
        let (bytes, source) = (real.as_os_str().as_bytes(), self.source.as_os_str());
        let source = source.as_bytes();
        let ends = matches!(bytes.get(source.len()), None | Some(b'/')) || source.ends_with(b"/");
        if !ends || !bytes.starts_with(source) {
            return None;
        }
        match &self.file {
            Some(name) => (real == self.source).then(|| PathBuf::from(name)),
            None => real
                .strip_prefix(&self.source)
                .ok()
                .filter(|rel| !rel.as_os_str().is_empty())
                .map(Path::to_path_buf),
        }
    }
}

/// The layers of a set of places, relative to one of them.
#[derive(Clone, Copy, PartialEq, Eq, Hash)]
enum Subset {
    Below,
    Above,
    Others,
}

pub struct Layers {
    /// `list[0]` is the original layer; mapping layers follow in increasing priority.
    pub list: Vec<Layer>,
    /// The place of every layer, shared by the names hidden while these are mounted.
    pub places: Arc<Places>,
    /// Subsets of `places` already handed out. Whiteouts share them: a set per hidden name would cost
    /// hundreds of kilobytes each with thousands of mods.
    subsets: Mutex<HashMap<(LayerId, Subset), Arc<Places>>>,
    /// True when the mountpoint did not exist and was created.
    pub created_mountpoint: bool,
}

impl Layers {
    /// The places of the layers with a lower priority than `layer`.
    pub fn below(&self, layer: LayerId) -> Arc<Places> {
        self.subset(layer, Subset::Below)
    }

    /// The places of the layers with a higher priority than `layer`.
    pub fn above(&self, layer: LayerId) -> Arc<Places> {
        self.subset(layer, Subset::Above)
    }

    /// The places of every layer but `layer`.
    pub fn others(&self, layer: LayerId) -> Arc<Places> {
        self.subset(layer, Subset::Others)
    }

    fn subset(&self, layer: LayerId, which: Subset) -> Arc<Places> {
        let mut subsets = self.subsets.lock();
        let set = subsets.entry((layer, which)).or_insert_with(|| {
            let keep = |l: &&Layer| match which {
                Subset::Below => l.id < layer,
                Subset::Above => l.id > layer,
                Subset::Others => l.id != layer,
            };
            Arc::new(self.list.iter().filter(keep).map(Layer::place).collect())
        });
        set.clone()
    }
}

fn open_dir(path: &Path) -> io::Result<OwnedFd> {
    Ok(openat(
        CWD,
        path,
        OFlags::RDONLY | OFlags::DIRECTORY | OFlags::CLOEXEC,
        Mode::empty(),
    )?)
}

/// Opens the mountpoint (creating it if missing) as layer 0 and one fd per mapping layer.
/// Missing sources are skipped with a warning and do not consume an id.
pub fn open_layers(root: &RootSpec) -> io::Result<Layers> {
    let mut created_mountpoint = false;
    if !root.mountpoint.exists() {
        std::fs::create_dir_all(&root.mountpoint)?;
        created_mountpoint = true;
    }
    let original = open_dir(&root.mountpoint)?;
    layers_over(root, original, created_mountpoint)
}

/// Opens the mapping layers of `root` on top of an already open original layer. Used by hot
/// updates, when the mountpoint path leads into the mount itself.
pub fn layers_over(
    root: &RootSpec,
    original: OwnedFd,
    created_mountpoint: bool,
) -> io::Result<Layers> {
    // Only roots fed by file mappings alone (AppData, "My Games") get a writable original.
    // A root with any directory mapping keeps its originals protected even without a create
    // layer: MO2 leaves out a missing overwrite/, and the game's Data must not become
    // writable then. Decided on the mappings, not on the layers that could be opened.
    let writable_original = root.layers.iter().all(|s| !s.is_directory);
    if writable_original {
        tracing::info!(root = %root.mountpoint.display(), "no create layer in this root; new files go to the real directory");
    }
    let mut list = vec![Layer {
        id: 0,
        dir: original,
        file: None,
        target: PathBuf::new(),
        create: writable_original,
        original: true,
        source: root.mountpoint.clone(),
    }];
    for spec in &root.layers {
        let (dir_path, file) = if spec.is_directory {
            (spec.source.as_path(), None)
        } else {
            match (spec.source.parent(), spec.source.file_name()) {
                (Some(p), Some(n)) => (p, Some(n.to_os_string())),
                _ => {
                    tracing::warn!(source = %spec.source.display(), "invalid file mapping source, skipping layer");
                    continue;
                }
            }
        };
        let dir = match open_dir(dir_path) {
            Ok(fd) => fd,
            Err(e) => {
                tracing::warn!(source = %spec.source.display(), error = %e, "mapping source unavailable, skipping layer");
                continue;
            }
        };
        if let Some(name) = &file
            && let Err(e) = rustix::fs::statat(
                &dir,
                name.as_os_str().as_bytes(),
                rustix::fs::AtFlags::empty(),
            )
        {
            tracing::warn!(source = %spec.source.display(), error = %e, "mapping source file unavailable, skipping layer");
            continue;
        }
        list.push(Layer {
            id: list.len(),
            dir,
            file,
            target: spec.target.clone(),
            create: spec.create_target,
            original: false,
            source: spec.source.clone(),
        });
    }
    let places = Arc::new(list.iter().map(Layer::place).collect());
    Ok(Layers {
        list,
        places,
        subsets: Mutex::default(),
        created_mountpoint,
    })
}

/// Names hidden from the merged tree.
#[derive(Default, Clone, Debug)]
pub struct Skip {
    /// Folded file name suffixes.
    pub suffixes: Vec<String>,
    /// Folded directory names.
    pub directories: Vec<Key>,
}

impl Skip {
    pub fn new(suffixes: &[String], directories: &[String]) -> Skip {
        Skip {
            suffixes: suffixes
                .iter()
                .filter(|s| !s.is_empty())
                .map(|s| String::from_utf8_lossy(&fold(OsStr::new(s)).0).into_owned())
                .collect(),
            directories: directories
                .iter()
                .filter(|d| !d.is_empty())
                .map(|d| fold(OsStr::new(d)))
                .collect(),
        }
    }

    pub fn skips_file(&self, name: &OsStr) -> bool {
        self.skips_file_key(&fold(name).0)
    }

    pub fn skips_dir(&self, name: &OsStr) -> bool {
        self.skips_dir_key(&fold(name).0)
    }

    /// `skips_file` for an already folded name.
    pub(crate) fn skips_file_key(&self, folded: &[u8]) -> bool {
        self.suffixes.iter().any(|s| folded.ends_with(s.as_bytes()))
    }

    /// `skips_dir` for an already folded name.
    pub(crate) fn skips_dir_key(&self, folded: &[u8]) -> bool {
        self.directories.iter().any(|d| d.0 == folded)
    }
}
