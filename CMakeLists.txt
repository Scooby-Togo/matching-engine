cmake_minimum_required(VERSION 3.16)
project(matching_engine C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()
add_compile_options(-Wall -Wextra)

add_library(engine STATIC
        order.c
        order_book.c
        order_map.c
        price_level.c)
target_include_directories(engine PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

# 対話CLI:  ./matching_cli
add_executable(matching_cli main.c)
target_link_libraries(matching_cli engine)

# 自動テスト: ./test_order_book
add_executable(test_order_book tests/test_order_book.c)
target_link_libraries(test_order_book engine)

# ベンチマーク: ./bench 1000000 [mixed|deep]   (Release ビルドで実行すること)
add_executable(bench tests/bench.c)
target_link_libraries(bench engine)
