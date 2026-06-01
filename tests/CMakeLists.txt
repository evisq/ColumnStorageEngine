find_package(GTest REQUIRED)

add_executable(column_storage_tests
    aggr.cpp
    column.cpp
    execute.cpp
    expr.cpp
    op_wrapper.cpp
    reader.cpp
    util.cpp
    writer.cpp
    ../src/execute/query_builder.cpp
    ../src/execute/query_registry.cpp
)

target_link_libraries(column_storage_tests PRIVATE
    column_storage
    GTest::gtest_main
)

include(GoogleTest)
gtest_discover_tests(column_storage_tests)
