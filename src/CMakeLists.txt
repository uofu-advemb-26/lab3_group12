# This is the main binary. List your C files here.
add_executable(lab3
    threads.c
    deadlocks.c
    )

pico_set_program_name(lab3 "lab3")
pico_set_program_version(lab3 "0.1")

# Modify the below lines to enable/disable output over UART/USB.
# These are mutually exclusive, only set one.
pico_enable_stdio_uart(lab3 1)
pico_enable_stdio_usb(lab3 0)

# Add the libraries to the build
target_link_libraries(lab3 PRIVATE
  pico_stdlib
  pico_multicore
  pico_async_context_freertos
  FreeRTOS-Kernel-Heap4
)

# The CYW43 is the Wifi/Bluetooth module. If the board is set to pico_w, this
# variable will be set and the wireless libraries added.
if(PICO_CYW43_SUPPORTED)
    # For led support on pico_w
    target_link_libraries(lab3 PRIVATE
        pico_cyw43_arch_none
    )
endif()

# Another pico macro which generates the uf2 file in addition to the elf
pico_add_extra_outputs(lab3)

find_program(OPENOCD openocd)
find_program(PICOTOOL picotool)

if(PICOTOOL)
    add_custom_target(flash COMMAND ${PICOTOOL} load -f $<TARGET_FILE:lab3>
        DEPENDS lab3 VERBATIM)
endif()
if(OPENOCD)
    set(OPENOCD_SEARCH_ARGS)
    if(OPENOCD_PATH)
        list(APPEND OPENOCD_SEARCH_ARGS -s "${OPENOCD_PATH}")
    endif()
    add_custom_target(openocd_flash
        COMMAND ${OPENOCD} ${OPENOCD_SEARCH_ARGS}
            -f interface/cmsis-dap.cfg -f target/rp2040.cfg
            -c "adapter speed 5000"
            -c "program \"$<TARGET_FILE:lab3>\" verify reset exit"
        DEPENDS lab3 VERBATIM)
endif()
