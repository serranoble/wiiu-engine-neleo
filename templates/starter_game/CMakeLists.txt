cmake_minimum_required(VERSION 3.16)
project(neleo_starter_game LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(NeleoEngine REQUIRED)

add_executable(starter_game
    src/main.cpp
)

target_link_libraries(starter_game PRIVATE Neleo::Engine)

neleo_configure_game_target(starter_game
    NAME "Neleo Starter"
    SHORTNAME "NeleoStarter"
    AUTHOR "Neleo Developer"
)
