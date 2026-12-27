//! mo2-vfs: FUSE virtual file system of the Mod Organizer 2 Linux port.
//!
//! Planned modules:
//! - `mapping`: parses the mapping list and groups destinations by mount root.
//! - `tree`: virtual tree built from the layers; case-insensitive lookup, exclusion masks.
//! - `fs`: the `fuser::Filesystem` implementation (inode, node, real file).
//! - `io_modes`: which open files the kernel reads by itself (FUSE passthrough).
//! - `session`: one mount per root; opens the original layer fd before mounting; state file.
//! - `spawn`: starts the programs of `spawn` requests in a process group of their own.
//! - `helper`: ends another mo2-vfs that stopped answering.
//! - `ipc`: line-delimited JSON protocol over stdin/stdout.
//! - `bin/mo2-vfs.rs`: arguments, logging, signals and the `ipc` loop.

pub mod fs;
pub mod helper;
pub mod inodes;
mod io_modes;
pub mod ipc;
pub mod layer;
pub mod mapping;
pub mod name;
pub mod ops;
pub mod session;
pub mod spawn;
pub mod state;
pub mod tree;
pub mod watch;
