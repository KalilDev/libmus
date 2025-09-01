add_library(
        mus SHARED
        src/libmus.c
        src/libmus_sink_fft.c
        src/music.c
)
target_include_directories(mus
        PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/public/include>
        $<INSTALL_INTERFACE:include>
)
target_compile_options(mus PRIVATE "-std=gnu23")

find_package(PkgConfig REQUIRED)

pkg_check_modules(FFT REQUIRED fftw3f)
target_link_libraries(mus ${FFT_LIBRARIES})
target_include_directories(mus PUBLIC ${FFT_INCLUDE_DIRS})
target_compile_options(mus PUBLIC ${FFT_CFLAGS_OTHER})

pkg_check_modules(PIPEWIRE REQUIRED libpipewire-0.3)
target_link_libraries(mus ${PIPEWIRE_LIBRARIES})
target_include_directories(mus PUBLIC ${PIPEWIRE_INCLUDE_DIRS})
target_compile_options(mus PUBLIC ${PIPEWIRE_CFLAGS_OTHER})

target_link_libraries(mus m)

target_compile_options(mus PRIVATE -O0)
target_include_directories(mus PRIVATE include/)

# Install the shared library
install(
        TARGETS mus
        LIBRARY DESTINATION lib
        ARCHIVE DESTINATION lib   # if static lib variants exist
        RUNTIME DESTINATION bin   # for Windows
)

# Install public headers
install(
        DIRECTORY public/include/
        DESTINATION include
)