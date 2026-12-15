cmake_minimum_required(VERSION 3.14)
project(DeliveryNodeUiPlugin LANGUAGES CXX)

if(DEFINED ENV{LOGOS_MODULE_BUILDER_ROOT})
    include($ENV{LOGOS_MODULE_BUILDER_ROOT}/cmake/LogosModule.cmake)
else()
    message(FATAL_ERROR "LogosModule.cmake not found. Set LOGOS_MODULE_BUILDER_ROOT (nix provides it).")
endif()

file(READ "${CMAKE_CURRENT_SOURCE_DIR}/metadata.json" METADATA_JSON)
string(JSON MODULE_NAME GET ${METADATA_JSON} name)

# The backend runs as the core module delivery_node_ui_backend ("backend": "module"). repc generates the
# replica glue from the .rep; modules().<dep> typed clients come from the dependencies' LIDL.
logos_module(
    NAME ${MODULE_NAME}
    REP_FILE src/delivery_node_ui.rep
    SOURCES
        src/DeliveryNodeBackend.h
        src/DeliveryNodeBackend.cpp
        src/RlnStatus.h
        src/RlnStatus.cpp
        src/NodeStatus.h
        src/NodeStatus.cpp
    INCLUDE_DIRS
        src
)
