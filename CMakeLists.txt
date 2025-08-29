cmake_minimum_required(VERSION 3.15)
project(rr-switcher VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_executable(rr-switcher src/main.cpp)
if (WIN32)
    target_link_libraries(rr-switcher PRIVATE user32)
endif()

# Enable static runtime if using MinGW (w64dev) optional
if (MINGW)
    target_link_options(rr-switcher PRIVATE -static -static-libgcc -static-libstdc++)
endif()
