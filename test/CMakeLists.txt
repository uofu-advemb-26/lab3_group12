add_executable(mytest
    test.c
    unity_config.c
    ../src/threads.c
    ../src/deadlocks.c
)

target_compile_definitions(mytest PRIVATE
    THREADS_TEST_BUILD
)
set(LAB_TEST_STARTUP_MS 3000 CACHE STRING "Delay before Unity starts, in milliseconds")
target_compile_definitions(mytest PRIVATE LAB_TEST_STARTUP_MS=${LAB_TEST_STARTUP_MS})

target_link_libraries(mytest PRIVATE
    pico_stdlib
    pico_async_context_freertos
    FreeRTOS-Kernel-Heap4
    unity
)

# The CYW43 is the Wifi/Bluetooth module. If the board is set to pico_w, this
# variable will be set and the wireless libraries added.
if(PICO_CYW43_SUPPORTED)
    target_link_libraries(mytest PRIVATE
        pico_cyw43_arch_none
    )
endif()

# Modify the below lines to enable/disable output over UART/USB.
# These are mutually exclusive, only set one.
pico_enable_stdio_uart(mytest 1)
pico_enable_stdio_usb(mytest 0)
pico_add_extra_outputs(mytest)

# This will speed up the simulation, since data won't be copied from the flash controller.
# It does make the binary non-persistent on a real microcontroller.
# pico_set_binary_type(mytest no_flash)

find_program(RENODE
# This is extra stuff so it can find the mac installation paths.
 NAMES renode macos_run.command Renode.exe
 PATHS /Applications/Renode.app/Contents/MacOS)

set(RENODE_FLAGS
  --disable-xwt
  --port -2
  --pid-file renode.pid
  --console
  )

if(RENODE)
    file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/renode")
    add_custom_target(simulate_test
        COMMAND ${RENODE} ${RENODE_FLAGS}
        -e "$ELF=@$<TARGET_FILE:mytest>; $WORKING=@${CMAKE_SOURCE_DIR}; $BUILD=@${CMAKE_BINARY_DIR}; include @${CMAKE_SOURCE_DIR}/simulate.resc; start"
        DEPENDS mytest VERBATIM)
endif()


find_program(OPENOCD openocd)
find_program(PICOTOOL picotool)

if(PICOTOOL)
    add_custom_target(flash_test COMMAND ${PICOTOOL} load -f $<TARGET_FILE:mytest>
        DEPENDS mytest VERBATIM)
endif()
if(OPENOCD)
    set(OPENOCD_SEARCH_ARGS)
    if(OPENOCD_PATH)
        list(APPEND OPENOCD_SEARCH_ARGS -s "${OPENOCD_PATH}")
    endif()
    add_custom_target(openocd_test
        COMMAND ${OPENOCD} ${OPENOCD_SEARCH_ARGS}
            -f interface/cmsis-dap.cfg -f target/rp2040.cfg
            -c "adapter speed 5000"
            -c "program \"$<TARGET_FILE:mytest>\" verify reset exit"
        DEPENDS mytest VERBATIM)
endif()

