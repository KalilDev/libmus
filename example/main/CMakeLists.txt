add_executable(main src/main.c
        ../../debug/music/include/working_music.h)
target_include_directories(main PRIVATE include/)
target_link_libraries(main PRIVATE m)
target_compile_options(main PRIVATE -O0)