set(CMAKE_AUTOMOC ON)

set(SRC
	main.cpp
	bluetoothmanager.cpp
	pairingagent.cpp
)
set(HEADERS
	bluetoothmanager.h
	pairingagent.h
)

add_library(${CMAKE_PROJECT_NAME} ${SRC} ${HEADERS} resources.qrc)

target_link_libraries(${CMAKE_PROJECT_NAME} PUBLIC
	AsteroidApp
	Qt5::Core
	Qt5::Qml
	Qt5::Quick
	Qt5::DBus)

install(TARGETS ${CMAKE_PROJECT_NAME}
	DESTINATION ${CMAKE_INSTALL_LIBDIR})
