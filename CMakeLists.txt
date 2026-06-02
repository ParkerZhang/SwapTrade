cmake_minimum_required(VERSION 3.10)
project(SwapTrade)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(QUICKFIX_ROOT "${CMAKE_SOURCE_DIR}/../quickfix")
set(HTTPLIB_ROOT "${CMAKE_SOURCE_DIR}/../llama.cpp/vendor/cpp-httplib")

include_directories(${QUICKFIX_ROOT}/include)
include_directories(${HTTPLIB_ROOT})

link_directories(${QUICKFIX_ROOT}/lib)

# OrderMatch executable (formerly SwapOrderMatch)
add_executable(OrderMatch
    ordermatch/src/main.cpp
    ordermatch/src/SwapOrderApp.cpp
    ordermatch/src/OrderStore.cpp
    ${HTTPLIB_ROOT}/httplib.cpp
)

target_link_libraries(OrderMatch
    ${QUICKFIX_ROOT}/lib/quickfix.lib
)

# ExecutorManagement executable
add_executable(ExecutorManagement
    executormanagement/src/main.cpp
    executormanagement/src/ExecutorApp.cpp
    executormanagement/src/OrderStore.cpp
    executormanagement/src/Matcher.cpp
    ${HTTPLIB_ROOT}/httplib.cpp
)

target_link_libraries(ExecutorManagement
    ${QUICKFIX_ROOT}/lib/quickfix.lib
)

# OrderManagement executable
add_executable(OrderManagement
    ordermanagement/src/main.cpp
    ordermanagement/src/OrderManager.cpp
    ordermanagement/src/OrderStore.cpp
    ${HTTPLIB_ROOT}/httplib.cpp
)

target_link_libraries(OrderManagement
    ${QUICKFIX_ROOT}/lib/quickfix.lib
)
