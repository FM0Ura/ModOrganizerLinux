cmake_minimum_required(VERSION 3.16)

# libbsarch is only available on Windows; without it, files are read from BSAs with
# bsatk (see organizercore.cpp)
if (WIN32)
	set(_mo2_with_libbsarch_default ON)
else()
	set(_mo2_with_libbsarch_default OFF)
endif()
option(MO2_WITH_LIBBSARCH "use libbsarch to read files from BSA archives"
	${_mo2_with_libbsarch_default})

# libsecret stores the Nexus and Steam logins in the Secret Service of the desktop
# (KWallet, GNOME Keyring); without it, they are kept in memory until Mod Organizer
# exits (spec of Phase 4a, section 3)
if (NOT WIN32)
	option(MO2_WITH_LIBSECRET "store logins in the Secret Service with libsecret" ON)
endif()

find_package(mo2-cmake CONFIG REQUIRED)

if (WIN32)
	find_package(usvfs CONFIG REQUIRED)
endif()

if (NOT WIN32)
	# replaced by -idirafter below
	set(MO2_CMAKE_DEPRECATED_UIBASE_INCLUDE OFF)
endif()

find_package(mo2-uibase CONFIG REQUIRED)

# the sources include the uibase headers without their uibase/ prefix (<log.h>, ...),
# see MO2_CMAKE_DEPRECATED_UIBASE_INCLUDE in the top-level CMakeLists.txt; on Linux, the
# directories are searched after the system ones: uibase's strings.h would hide the
# system <strings.h>, which glibc's <string.h> includes in an extern "C" block (the
# MOBase functions of uibase's strings.h would then get C linkage); moc only takes -I
set(_organizer_uibase_include_options)
set(_organizer_uibase_moc_options)
if (NOT WIN32)
	# the same directories as the mo2-uibase package adds with
	# MO2_CMAKE_DEPRECATED_UIBASE_INCLUDE (<prefix>/lib/cmake/mo2-uibase/../../..)
	get_filename_component(_uibase_prefix "${mo2-uibase_DIR}/../../.." ABSOLUTE)
	foreach(_dir uibase uibase/game_features)
		list(APPEND _organizer_uibase_include_options
			"SHELL:-idirafter ${_uibase_prefix}/include/${_dir}")
		list(APPEND _organizer_uibase_moc_options "-I${_uibase_prefix}/include/${_dir}")
	endforeach()
endif()
find_package(mo2-archive CONFIG REQUIRED)
find_package(mo2-lootcli-header CONFIG REQUIRED)
find_package(mo2-bsatk CONFIG REQUIRED)
find_package(mo2-esptk CONFIG REQUIRED)
find_package(mo2-dds-header CONFIG REQUIRED)
if (MO2_WITH_LIBBSARCH)
	find_package(mo2-libbsarch CONFIG REQUIRED)
endif()

find_package(Qt6 REQUIRED COMPONENTS WebEngineWidgets WebSockets NetworkAuth)
if (WIN32)
	find_package(Boost CONFIG REQUIRED COMPONENTS program_options thread interprocess signals2 uuid accumulators)
	set(_organizer_boost
		Boost::program_options Boost::signals2 Boost::uuid Boost::accumulators)
else()
	# interprocess, signals2, uuid and accumulators are header-only and some
	# distributions (Fedora) install no CMake package for them
	find_package(Boost CONFIG REQUIRED COMPONENTS program_options thread)
	set(_organizer_boost Boost::program_options Boost::thread Boost::headers)
endif()
find_package(7zip CONFIG REQUIRED)
find_package(lz4 CONFIG REQUIRED)
find_package(ZLIB REQUIRED)

add_executable(organizer)
set_target_properties(organizer PROPERTIES
	OUTPUT_NAME "ModOrganizer"
	WIN32_EXECUTABLE TRUE)

# disable translations because we want to be able to install somewhere else if
# required
mo2_configure_target(organizer WARNINGS 4 TRANSLATIONS OFF)

# mo2_configure_target() adds every source file under src/; keep the platform-specific
# ones for the current platform only:
# - Windows: everything except src/linux/,
# - Linux: src/linux/<name>_linux.cpp replace the Windows-only files below (and the
#   header of usvfsconnector.cpp, for moc), resource scripts and manifests are
#   Windows-only; the files that mix shared and Win32 code (env*.cpp, shared/util.cpp,
#   main.cpp, pluginlist.cpp, ...) are built on both platforms, with their Win32
#   functions in #ifdef _WIN32 blocks, and src/linux/<name>_linux.cpp implement those
#   functions on Linux; src/linux/win32compat_linux.h (included by pch.h) has the few
#   Win32 functions that the shared code calls directly.
#
# On Linux, the data tree (shared/ file register), the filesystem part of env and the
# Win32 replacements of util_linux.cpp and win32compat_linux.cpp are built as a static
# library, organizer_datatree, and the rest of env, except env.cpp
# (which needs the settings), as organizer_env, the file tree of archives used by
# the installation as organizer_archivetree, the Linux parts of running programs
# (the virtual file system connector, spawn and the availability of LOOT, and the
# plugin folders) as
# organizer_launch, with its posix_spawn() call in organizer_posixspawn (built without
# src/ in the include path, where spawn.h hides the <spawn.h> of the system), and the
# desktop integration (logins in the Secret Service and the nxm:// handler) as
# organizer_desktop; the application links them and so do the unit tests (tests/),
# without the rest of the application.
set(_organizer_datatree_sources
	shared/directoryentry.cpp
	shared/fileentry.cpp
	shared/fileregister.cpp
	shared/filesorigin.cpp
	shared/originconnection.cpp
	linux/envfs_linux.cpp
	linux/util_linux.cpp
	linux/win32compat_linux.cpp)

set(_organizer_env_sources
	envmetrics.cpp
	envmodule.cpp
	envsecurity.cpp
	envshell.cpp
	envshortcut.cpp
	envwindows.cpp
	linux/appimage_linux.cpp
	linux/envdump_linux.cpp
	linux/envmetrics_linux.cpp
	linux/envmodule_linux.cpp
	linux/envsecurity_linux.cpp
	linux/envshell_linux.cpp
	linux/envshortcut_linux.cpp
	linux/envwindows_linux.cpp)

set(_organizer_launch_sources
	filemappingbuilder.cpp
	pluginpaths.cpp
	virtualizedpaths.cpp
	shared/appconfig.cpp
	linux/exitcodes_linux.cpp
	linux/hostdeps_linux.cpp
	linux/loot_linux.cpp
	linux/privatetemp_linux.cpp
	linux/protonlauncher_linux.cpp
	linux/spawn_linux.cpp
	linux/vfsbridge_linux.cpp
	linux/vfsclient_linux.cpp
	linux/vfsconnector_linux.cpp
	linux/vfstimeouts_linux.cpp)

# the desktop integration of the Linux build: logins in the Secret Service
# (secretstore_linux.cpp, over secretservice_linux.cpp) and the nxm:// handler
# (nxmhandler_linux.cpp), spec of Phase 4a
# and the display check of main() (displaycheck_linux.cpp, Phase 4c.2), the update of the
# AppImage (selfupdate_linux.cpp, Phase 5) and the message about the files of the
# single-instance check left by another user (instancefiles_linux.cpp)
set(_organizer_desktop_sources
	fileicons.cpp
	linux/displaycheck_linux.cpp
	linux/instancefiles_linux.cpp
	linux/nxmhandler_linux.cpp
	modllink.cpp
	nexuspage.cpp
	settingsutilities.cpp
	linux/secretstore_linux.cpp
	linux/selfupdate_linux.cpp
	linux/settingsutilities_linux.cpp)

# the modlists (export a profile as a .mo2list and import it): the model and the
# code without interface. Append the .cpp files of modlists/ that do not use widgets.
set(_organizer_modlists_sources
	modlists/exportbuilder.cpp
	modlists/exportreview.cpp
	modlists/guidedmatch.cpp
	modlists/importsummary.cpp
	modlists/importplan.cpp
	modlists/importreview.cpp
	modlists/pendingimport.cpp
	modlists/installorder.cpp
	modlists/mo2listzip.cpp
	modlists/pathmarkers.cpp
	modlists/plan.cpp)

get_target_property(_organizer_sources organizer SOURCES)
set(_organizer_platform_sources)
foreach(_source IN LISTS _organizer_sources)
	file(RELATIVE_PATH _relative ${CMAKE_CURRENT_SOURCE_DIR} ${_source})
	if (WIN32)
		if (_relative MATCHES "^linux/")
			continue()
		endif()
	else()
		if (_relative MATCHES "^(envfs|spawn|usvfsconnector|shared/windows_error)\\.cpp$"
				OR _relative STREQUAL "usvfsconnector.h"
				OR _relative MATCHES "\\.(rc|manifest)$"
				OR _relative IN_LIST _organizer_datatree_sources
				OR _relative IN_LIST _organizer_env_sources
				OR _relative IN_LIST _organizer_launch_sources
				OR _relative IN_LIST _organizer_desktop_sources
				OR _relative IN_LIST _organizer_modlists_sources
				OR _relative STREQUAL "linux/posixspawn_linux.cpp"
				OR _relative STREQUAL "linux/secretservice_linux.cpp"
				OR _relative STREQUAL "archivefiletree.cpp"
				OR _relative STREQUAL "resources.qrc")
			continue()
		endif()
	endif()
	list(APPEND _organizer_platform_sources ${_source})
endforeach()

# Linux: resources.qrc embeds qt.conf at :/qt/etc/qt.conf, where Qt reads it first; its
# Plugins=dlls is the layout of the Windows package, with it Qt only looks for its
# plugins (the platform plugin included) in <bin>/dlls and the QApplication cannot be
# created. The Linux build compiles a copy of resources.qrc without that resource, so Qt
# uses its default plugin path. The copy is in the build tree: its files are absolute
# paths, each one with its resource name as alias.
if (NOT WIN32)
	set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
		${CMAKE_CURRENT_SOURCE_DIR}/resources.qrc)
	file(READ ${CMAKE_CURRENT_SOURCE_DIR}/resources.qrc _organizer_qrc)
	string(REGEX REPLACE
		"[ \t]*<qresource prefix=\"/qt/etc\">[ \t\r\n]*<file>qt\\.conf</file>[ \t\r\n]*</qresource>[ \t]*\r?\n"
		"" _organizer_qrc "${_organizer_qrc}")
	if (_organizer_qrc MATCHES "qt\\.conf")
		message(FATAL_ERROR "resources.qrc: could not remove the qt.conf resource")
	endif()
	string(REGEX REPLACE "<file>([^<]+)</file>" "<file alias=\"\\1\">\\1</file>"
		_organizer_qrc "${_organizer_qrc}")
	string(REGEX REPLACE "(<file alias=\"[^\"]*\">)([^<]+)</file>"
		"\\1${CMAKE_CURRENT_SOURCE_DIR}/\\2</file>" _organizer_qrc "${_organizer_qrc}")
	file(CONFIGURE OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/resources_linux.qrc
		CONTENT "${_organizer_qrc}" @ONLY)
	list(APPEND _organizer_platform_sources ${CMAKE_CURRENT_BINARY_DIR}/resources_linux.qrc)
endif()

set_property(TARGET organizer PROPERTY SOURCES ${_organizer_platform_sources})

if (NOT WIN32)
	add_library(organizer_datatree STATIC ${_organizer_datatree_sources})
	mo2_configure_target(organizer_datatree
		NO_SOURCES WARNINGS 4 TRANSLATIONS OFF AUTOMOC OFF)
	target_precompile_headers(organizer_datatree PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/pch.h)
	target_include_directories(organizer_datatree PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
	# public: the headers of the data tree need them, and so does the precompiled
	# header that the tests reuse
	target_link_libraries(organizer_datatree PUBLIC
		mo2::uibase mo2::bsatk ${_organizer_boost}
		Qt6::WebEngineWidgets Qt6::WebSockets Qt6::NetworkAuth)
	target_compile_options(organizer_datatree PUBLIC ${_organizer_uibase_include_options})

	# the version of Mod Organizer, from version.rc like on Windows (where it is read
	# from the resources of the executable), for createVersionInfo() in util_linux.cpp
	file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/version.rc" _organizer_version_line
		REGEX "^#define VER_FILEVERSION_STR ")
	string(REGEX MATCH "\"([^\"\\\\]*)" _ "${_organizer_version_line}")
	set(_organizer_version "${CMAKE_MATCH_1}")
	file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/version.rc" _organizer_fileflags_line
		REGEX "^FILEFLAGS ")
	if (_organizer_fileflags_line MATCHES "VS_FF_PRERELEASE")
		set(_organizer_prerelease 1)
	else()
		set(_organizer_prerelease 0)
	endif()
	if (NOT _organizer_version)
		message(FATAL_ERROR "no VER_FILEVERSION_STR in version.rc")
	endif()
	# the release builds (build.sh with MO2_VERSION) set the version of the port,
	# 2.5.2.N; that is never a prerelease
	set(MO2_VERSION_OVERRIDE "" CACHE STRING
		"version of Mod Organizer instead of the one in version.rc")
	if (MO2_VERSION_OVERRIDE)
		if (NOT MO2_VERSION_OVERRIDE MATCHES "^[0-9]+\\.[0-9]+\\.[0-9]+(\\.[0-9]+)?$")
			message(FATAL_ERROR
				"MO2_VERSION_OVERRIDE '${MO2_VERSION_OVERRIDE}' is not X.Y.Z or X.Y.Z.N")
		endif()
		set(_organizer_version "${MO2_VERSION_OVERRIDE}")
		set(_organizer_prerelease 0)
	endif()
	target_compile_definitions(organizer_datatree PUBLIC
		MO2_VERSION_STRING="${_organizer_version}"
		MO2_VERSION_PRERELEASE=${_organizer_prerelease})

	add_library(organizer_env STATIC ${_organizer_env_sources})
	mo2_configure_target(organizer_env
		NO_SOURCES WARNINGS 4 TRANSLATIONS OFF AUTOMOC OFF)
	target_precompile_headers(organizer_env REUSE_FROM organizer_datatree)
	target_link_libraries(organizer_env PUBLIC organizer_datatree)

	add_library(organizer_archivetree STATIC archivefiletree.cpp)
	mo2_configure_target(organizer_archivetree
		NO_SOURCES WARNINGS 4 TRANSLATIONS OFF AUTOMOC OFF)
	target_precompile_headers(organizer_archivetree REUSE_FROM organizer_datatree)
	target_link_libraries(organizer_archivetree PUBLIC organizer_datatree mo2::archive)

	# no include path, no precompiled header and no libraries: its <spawn.h> must be
	# the one of the system
	add_library(organizer_posixspawn STATIC linux/posixspawn_linux.cpp)
	mo2_configure_target(organizer_posixspawn
		NO_SOURCES WARNINGS 4 TRANSLATIONS OFF AUTOMOC OFF)

	# libsecret, without the precompiled header and without Qt: GLib's headers break
	# under Qt's `signals` macro (secretservice_linux.h has neither GLib nor Qt)
	if (MO2_WITH_LIBSECRET)
		find_package(PkgConfig REQUIRED)
		pkg_check_modules(LIBSECRET REQUIRED IMPORTED_TARGET libsecret-1)
		add_library(organizer_secretservice STATIC linux/secretservice_linux.cpp)
		mo2_configure_target(organizer_secretservice
			NO_SOURCES WARNINGS 4 TRANSLATIONS OFF AUTOMOC OFF)
		target_link_libraries(organizer_secretservice PRIVATE PkgConfig::LIBSECRET)
	endif()

	add_library(organizer_launch STATIC ${_organizer_launch_sources})
	mo2_configure_target(organizer_launch
		NO_SOURCES WARNINGS 4 TRANSLATIONS OFF AUTOMOC OFF)
	target_precompile_headers(organizer_launch REUSE_FROM organizer_datatree)
	target_link_libraries(organizer_launch PUBLIC
		organizer_env mo2::lootcli-header organizer_posixspawn)

	add_library(organizer_desktop STATIC ${_organizer_desktop_sources})
	mo2_configure_target(organizer_desktop
		NO_SOURCES WARNINGS 4 TRANSLATIONS OFF AUTOMOC OFF)
	target_precompile_headers(organizer_desktop REUSE_FROM organizer_datatree)
	target_link_libraries(organizer_desktop PUBLIC organizer_launch)
	if (MO2_WITH_LIBSECRET)
		target_link_libraries(organizer_desktop PUBLIC organizer_secretservice)
		target_compile_definitions(organizer_desktop PUBLIC MO2_WITH_LIBSECRET)
	endif()

	# Qt6::CorePrivate: QZipReader (the .mo2list reader)
	find_package(Qt6 REQUIRED COMPONENTS CorePrivate)
	add_library(organizer_modlists STATIC ${_organizer_modlists_sources})
	mo2_configure_target(organizer_modlists
		NO_SOURCES WARNINGS 4 TRANSLATIONS OFF AUTOMOC OFF)
	target_precompile_headers(organizer_modlists REUSE_FROM organizer_datatree)
	target_link_libraries(organizer_modlists PUBLIC organizer_datatree Qt6::CorePrivate)

	target_link_libraries(organizer PRIVATE
		organizer_modlists organizer_desktop organizer_launch organizer_archivetree organizer_env
		organizer_datatree)
endif()

# we add translations "manually" to handle MO2_INSTALL_IS_BIN
mo2_add_translations(organizer
	INSTALL_RELEASE
	INSTALL_DIRECTORY "${_bin}/translations"
	SOURCES ${CMAKE_CURRENT_SOURCE_DIR})

if (WIN32)
	mo2_set_project_to_run_from_install(
		organizer EXECUTABLE ${CMAKE_INSTALL_PREFIX}/${_bin}/ModOrganizer.exe)

	target_link_libraries(organizer PRIVATE
		Shlwapi Bcrypt usvfs::usvfs Version Dbghelp)
else()
	# MSVC finds "header.h" included from the generated ui_*.h files in the directory of
	# the source that includes them, GCC only through the include path
	target_include_directories(organizer PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
	target_compile_options(organizer PRIVATE ${_organizer_uibase_include_options})
	set_property(TARGET organizer APPEND PROPERTY
		AUTOMOC_MOC_OPTIONS ${_organizer_uibase_moc_options})
	target_link_libraries(organizer PRIVATE ${CMAKE_DL_LIBS})
endif()

target_link_libraries(organizer PRIVATE
	mo2::uibase mo2::archive
	mo2::bsatk mo2::esptk mo2::lootcli-header
	${_organizer_boost}
	Qt6::WebEngineWidgets Qt6::WebSockets Qt6::NetworkAuth)

if (MO2_WITH_LIBBSARCH)
	target_link_libraries(organizer PRIVATE mo2::libbsarch)
	target_compile_definitions(organizer PRIVATE MO2_WITH_LIBBSARCH)
endif()

if (WIN32)
	install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/dlls.manifest.qt6"
			DESTINATION ${_bin}/dlls
			CONFIGURATIONS Release RelWithDebInfo
			RENAME dlls.manifest)
	install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/dlls.manifest.debug.qt6"
			DESTINATION ${_bin}/dlls
			CONFIGURATIONS Debug
			RENAME dlls.manifest)
endif()

# stylesheets, tutorials and resources are next to the executable on every platform
if (NOT MO2_SKIP_STYLESHEETS_INSTALL)
	install(
		DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/stylesheets"
		DESTINATION ${_bin})
endif()

if (NOT MO2_SKIP_TUTORIALS_INSTALL)
	install(
		DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/tutorials"
		DESTINATION ${_bin})
endif()

install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/resources/markdown.html"
	DESTINATION ${_bin}/resources)

if (WIN32)
	# install ModOrganizer.exe itself
	install(FILES $<TARGET_FILE:organizer> DESTINATION ${_bin})

	# install dependencies DLLs
	if (MO2_WITH_LIBBSARCH)
		install(FILES $<TARGET_FILE:mo2::libbsarch> DESTINATION ${_bin}/dlls)
	endif()
	install(FILES $<TARGET_FILE:7zip::7zip> DESTINATION ${_bin}/dlls)

	# this may copy over the ones from uibase/usvfs
	# - when building with mob, this should not matter as the files should be identical
	# - when building standalone, this should help having matching USVFS DLL between the
	#   build and the installation
	# - this may cause issue with uibase in standalone mode if the installed version does
	#   not match the one used for the build, but there would be other issue anyway (e.g.
	#   different uibase.dll between modorganizer and plugins)
	#
	install(FILES
		$<TARGET_FILE:mo2::uibase>
		$<TARGET_FILE:usvfs_x64::usvfs_dll>
		$<TARGET_FILE:usvfs_x86::usvfs_dll>
		$<TARGET_FILE:usvfs_x64::usvfs_proxy>
		$<TARGET_FILE:usvfs_x86::usvfs_proxy>
	DESTINATION ${_bin})

	# do not install PDB if CMAKE_INSTALL_PREFIX is "bin"
	if (NOT MO2_INSTALL_IS_BIN)
		install(FILES $<TARGET_PDB_FILE:organizer> DESTINATION pdb)
	endif()

	mo2_deploy_qt(
		DIRECTORY ${_bin}
		BINARIES ModOrganizer.exe $<TARGET_FILE_NAME:mo2::uibase>)
else()
	# the shared libraries (libuibase.so, libmo2-archive.so, 7z.so, ...) are in lib/,
	# next to bin/
	set_target_properties(organizer PROPERTIES INSTALL_RPATH "$ORIGIN/../lib")
	install(TARGETS organizer RUNTIME DESTINATION ${_bin})
endif()

# set source groups for VS
mo2_add_filter(NAME src/application GROUPS
	iuserinterface
	commandline
	main
	moapplication
	moshortcut
	multiprocess
	sanitychecks
	selfupdater
	systemtraymanager
	updatedialog
)

mo2_add_filter(NAME src/browser GROUPS
	browserdialog
	browserview
)

mo2_add_filter(NAME src/categories GROUPS
	categories
	categoriestable
	categoriesdialog
	categoryimportdialog
)

mo2_add_filter(NAME src/core GROUPS
	archivefiletree
	githubpp
	installationmanager
	nexusinterface
	nexusoauthlogin
	nexusoauthtokens
	nexusoauthconfig
	nxmaccessmanager
	organizercore
	game_features
	plugincontainer
	apiuseraccount
	processrunner
	qdirfiletree
	virtualfiletree
	uilocker
)

mo2_add_filter(NAME src/dialogs GROUPS
	aboutdialog
	activatemodsdialog
	credentialsdialog
	filedialogmemory
	forcedloaddialog
	forcedloaddialogwidget
	listdialog
	messagedialog
	motddialog
	overwriteinfodialog
	queryoverwritedialog
	problemsdialog
	savetextasdialog
	selectiondialog
	syncoverwritedialog
	transfersavesdialog
	waitingonclosedialog
)

mo2_add_filter(NAME src/downloads GROUPS
	downloadlist
	downloadlistview
	downloadmanager
)

mo2_add_filter(NAME src/env GROUPS
	env
	envdump
	envfs
	envmetrics
	envmodule
	envsecurity
	envshell
	envshortcut
	envwindows
)

mo2_add_filter(NAME src/executables GROUPS
	executableslist
	editexecutablesdialog
)

mo2_add_filter(NAME src/instances GROUPS
	createinstancedialog
	createinstancedialogpages
	instancemanager
	instancemanagerdialog
)

mo2_add_filter(NAME src/loot GROUPS
	loot
	lootdialog
)

mo2_add_filter(NAME src/mainwindow GROUPS
	datatab
	downloadstab
	iconfetcher
	filetree
	filetreeitem
	filetreemodel
	mainwindow
	savestab
	statusbar
)

mo2_add_filter(NAME src/modinfo GROUPS
	modinfo
	modinfobackup
	modinfoforeign
	modinfooverwrite
	modinforegular
	modinfoseparator
	modinfowithconflictinfo
)

mo2_add_filter(NAME src/modinfo/dialog GROUPS
	modinfodialog
	modinfodialogcategories
	modinfodialogconflicts
	modinfodialogconflictsmodels
	modinfodialogesps
	modinfodialogfiletree
	modinfodialogfwd
	modinfodialogimages
	modinfodialognexus
	nexusimagecache
	nexuspagepanel
	modinfodialogtab
	modinfodialogtextfiles
)

mo2_add_filter(NAME src/modinfo/dialog/widgets GROUPS
	modidlineedit
)

mo2_add_filter(NAME src/modlist GROUPS
	modlist
	modlistdropinfo
	modlistsortproxy
	modlistbypriorityproxy
)

mo2_add_filter(NAME src/modlist/view GROUPS
	filterlist
	modlistview
	modlistviewactions
	modlistcontextmenu
	modflagicondelegate
	modcontenticondelegate
	modconflicticondelegate
	modlistversiondelegate
)

mo2_add_filter(NAME src/plugins GROUPS
	pluginlist
	pluginlistsortproxy
	pluginlistview
	pluginlistcontextmenu
)

mo2_add_filter(NAME src/previews GROUPS
	previewdialog
	previewgenerator
)

mo2_add_filter(NAME src/profiles GROUPS
	profile
	profileinputdialog
	profilesdialog
)

mo2_add_filter(NAME src/proxies GROUPS
	downloadmanagerproxy
	executableslistproxy
	gamefeaturesproxy
	instancemanagerproxy
	modlistproxy
	organizerproxy
	pluginlistproxy
	proxyutils
)

mo2_add_filter(NAME src/register GROUPS
	shared/directoryentry
	shared/fileentry
	shared/filesorigin
	shared/fileregister
	shared/fileregisterfwd
	shared/originconnection
	directoryrefresher
)

mo2_add_filter(NAME src/settings GROUPS
	settings
	settingsutilities
)

mo2_add_filter(NAME src/settingsdialog GROUPS
	settingsdialog
	settingsdialogdiagnostics
	settingsdialoggeneral
	settingsdialognexus
	settingsdialogpaths
	settingsdialogplugins
	settingsdialogworkarounds
	settingsdialogmodlist
	settingsdialogtheme
	disableproxyplugindialog
)

mo2_add_filter(NAME src/utilities GROUPS
	shared/appconfig
	bbcode
	csvbuilder
	persistentcookiejar
	serverinfo
	spawn
	shared/util
	usvfsconnector
	shared/windows_error
	thread_utils
	json
	glob_matching
)

mo2_add_filter(NAME src/widgets GROUPS
	colortable
	genericicondelegate
	filerenamer
	icondelegate
	lcdnumber
	loglist
	loghighlighter
	noeditdelegate
	qtgroupingproxy
	texteditor
	viewmarkingscrollbar
	modelutils
	copyeventfilter
)
