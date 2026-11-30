add_library(nova_explorer STATIC explorer.cpp http.cpp http_server.cpp http_response_parser.cpp
    rpc_snapshot_source.cpp snapshot_response_parser.cpp)
nova_apply_project_options(nova_explorer)
target_include_directories(nova_explorer PUBLIC "${CMAKE_SOURCE_DIR}/src")
target_link_libraries(nova_explorer PUBLIC nova_chain nova_consensus nova_primitives nova_wallet)
if(WIN32)
    target_link_libraries(nova_explorer PRIVATE ws2_32)
endif()

add_executable(nova-explorer main.cpp)
target_link_libraries(nova-explorer PRIVATE nova_version)
nova_apply_project_options(nova-explorer)
find_package(Threads REQUIRED)
target_link_libraries(nova-explorer PRIVATE nova_explorer Threads::Threads)
