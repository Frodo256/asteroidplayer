cmake_minimum_required(VERSION 3.20)

project(
	asteroidplayer
	VERSION 0.1.0
	DESCRIPTION "Jellyfin music player for AsteroidOS"
)

# CPack's DEB generator defaults to /usr; keep the install prefix and the
# packaging prefix aligned so the launcher wrapper and installed .so match.
if(CMAKE_INSTALL_PREFIX_INITIALIZED_TO_DEFAULT)
	set(CMAKE_INSTALL_PREFIX "/usr" CACHE PATH "Install prefix" FORCE)
endif()

find_package(ECM REQUIRED NO_MODULE)
find_package(AsteroidApp6 REQUIRED)
find_package(Qt6 COMPONENTS Core Qml Quick Network Multimedia MultimediaPrivate DBus REQUIRED)

set(CMAKE_MODULE_PATH ${ECM_MODULE_PATH} ${ASTEROID_MODULE_PATH})

include(FeatureSummary)
include(GNUInstallDirs)
include(ECMFindQmlModule)
include(Asteroid6CMakeSettings)
include(Asteroid6Translations)

add_subdirectory(src)

configure_file(
	${CMAKE_CURRENT_SOURCE_DIR}/asteroidplayer.in
	${CMAKE_BINARY_DIR}/asteroidplayer
	@ONLY
)

install(
	PROGRAMS ${CMAKE_BINARY_DIR}/asteroidplayer
	DESTINATION ${CMAKE_INSTALL_BINDIR}
)

configure_file(
	${CMAKE_CURRENT_SOURCE_DIR}/asteroidplayer.desktop.template
	${CMAKE_BINARY_DIR}/asteroidplayer.desktop
	COPYONLY
)

install(
	FILES ${CMAKE_BINARY_DIR}/asteroidplayer.desktop
	DESTINATION ${CMAKE_INSTALL_DATADIR}/applications
)

feature_summary(WHAT ALL FATAL_ON_MISSING_REQUIRED_PACKAGES)

set(CMAKE_INSTALL_SO_NO_EXE 0 CACHE INTERNAL "Install .so files with execute permission.")
set(CPACK_PACKAGING_INSTALL_PREFIX "${CMAKE_INSTALL_PREFIX}")
set(CPACK_GENERATOR "DEB")
string(TOLOWER "${CMAKE_PROJECT_NAME}" lcproject_name)
set(CPACK_DEBIAN_FILE_NAME "${lcproject_name}-${CMAKE_PROJECT_VERSION}.ipk")
set(CPACK_DEBIAN_PACKAGE_SECTION "multimedia")
set(CPACK_DEBIAN_PACKAGE_DEPENDS "libasteroidapp6-2, libkeepalive1, qtmultimedia-qmlplugins, qtmultimedia-plugins")
set(CPACK_STRIP_FILES TRUE)
if ($ENV{OECORE_TARGET_ARCH} MATCHES "i686")
    set(CPACK_DEBIAN_PACKAGE_ARCHITECTURE "qemux86")
else()
    set(CPACK_DEBIAN_PACKAGE_ARCHITECTURE "armv7vehf-neon")
endif()
if (NOT CPACK_PACKAGE_CONTACT)
    set(CPACK_PACKAGE_CONTACT "AsteroidOS <community@asteroidos.org>")
    message(WARNING "No package contact specified: using ${CPACK_PACKAGE_CONTACT}")
endif()
include(CPack)
