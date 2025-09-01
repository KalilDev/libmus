add_library(
        mus_flutter SHARED
        src/libmus_flutter.c
)
target_include_directories(mus_flutter
        PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/public/include>
        $<INSTALL_INTERFACE:include>
)
target_compile_options(mus_flutter PRIVATE "-std=gnu23")

target_link_libraries(mus_flutter PRIVATE mus)
target_compile_options(mus_flutter PRIVATE -O0)
target_include_directories(mus_flutter PRIVATE include/)

# Install the shared library
install(
        TARGETS mus_flutter
        LIBRARY DESTINATION lib
        ARCHIVE DESTINATION lib   # if static lib variants exist
        RUNTIME DESTINATION bin   # for Windows
)

# Install public headers
install(
        DIRECTORY public/include/
        DESTINATION include
)