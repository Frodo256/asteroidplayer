set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

set(SRC
	main.cpp
	btmediacontrol.cpp
	buttonwatchercontrol.cpp
	configmanager.cpp
	jellyfinclient.cpp
	cachemanager.cpp
	librarybrowser.cpp
	playermanager.cpp
	systemvolume.cpp
)

set(HEADERS
	btmediacontrol.h
	buttonwatchercontrol.h
	configmanager.h
	jellyfinclient.h
	cachemanager.h
	librarybrowser.h
	playermanager.h
	systemvolume.h
)

add_library(${CMAKE_PROJECT_NAME} ${SRC} ${HEADERS} resources.qrc)
set_target_properties(${CMAKE_PROJECT_NAME} PROPERTIES PREFIX "")

target_link_libraries(${CMAKE_PROJECT_NAME} PUBLIC
	Asteroid::AsteroidApp6
	Qt6::Core
	Qt6::Qml
	Qt6::Quick
	Qt6::Network
	Qt6::Multimedia
	Qt6::MultimediaPrivate
	Qt6::DBus
)

install(TARGETS ${CMAKE_PROJECT_NAME}
	DESTINATION ${CMAKE_INSTALL_LIBDIR})
