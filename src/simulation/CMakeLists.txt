include(FetchContent)

FetchContent_Declare(
  yaml-cpp
  GIT_REPOSITORY https://github.com/jbeder/yaml-cpp.git
  GIT_TAG master
)

# Turn off extra binaries in YAML-cpp build system
set(YAML_CPP_BUILD_CONTRIB OFF)
set(YAML_CPP_BUILD_TOOLS OFF)
FetchContent_MakeAvailable(yaml-cpp)

set (SHARED_SRC
    car.cpp
    flowGenerator.cpp
    highway.cpp
    strategy.cpp
    laneInfo.cpp
    packetStream.cpp
    random.cpp)

set (SETUP_SRC
    parserFactory.cpp
    parser.cpp
    initialState.cpp
    )

set (SIMULATION_SRC
    logger.cpp
    simulator.cpp
    packetStream.cpp)

find_package(libpqxx CONFIG REQUIRED)

add_library(shared ${SHARED_SRC})
add_library(setup ${SETUP_SRC})
add_library(simulation ${SIMULATION_SRC})


# Create pqxx Interface library wrapper to prevent duplicate linkage
add_library(pqxx_import STATIC IMPORTED)
find_library(pqxx_lib NAMES libpqxx.a PATHS ${libpqxx_DIR}/../../)
get_target_property(pqxx_inc libpqxx::pqxx INTERFACE_INCLUDE_DIRECTORIES)
get_target_property(pqxx_link_libs libpqxx::pqxx INTERFACE_LINK_LIBRARIES)

set_target_properties(pqxx_import PROPERTIES IMPORTED_LOCATION ${pqxx_lib}
                                              INTERFACE_INCLUDE_DIRECTORIES ${pqxx_inc}
                                              INTERFACE_LINK_LIBRARIES ${pqxx_link_libs})
add_library(pqxx_wrapper INTERFACE)
target_link_libraries(pqxx_wrapper INTERFACE pqxx_import)

target_link_libraries(setup PUBLIC yaml-cpp::yaml-cpp)
target_link_libraries(simulation PUBLIC setup shared PRIVATE database pqxx_wrapper)

