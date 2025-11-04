# == DO NOT EDIT THE FOLLOWING LINES for the Raspberry Pi Pico VS Code Extension to work ==
if(WIN32)
    set(USERHOME $ENV{USERPROFILE})
else()
    set(USERHOME $ENV{HOME})
endif()
set(sdkVersion 2.2.0)
set(toolchainVersion 14_2_Rel1)
set(picotoolVersion 2.2.0-a4)
set(picoVscode ${USERHOME}/.pico-sdk/cmake/pico-vscode.cmake)
if (EXISTS ${picoVscode})
    include(${picoVscode})
endif()
# ====================================================================================
set(PICO_BOARD pico CACHE STRING "Board type")

cmake_minimum_required(VERSION 3.13)

# -----------------------------------------------------------------------------
# Project setup
# -----------------------------------------------------------------------------
include(pico_sdk_import.cmake)
project(SOES_RP2040 C CXX ASM)
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)

# Initialize Pico SDK
pico_sdk_init()

# -----------------------------------------------------------------------------
# Source files
# -----------------------------------------------------------------------------
set(SOES_SOURCES
    soes/ecat_slv.c
    soes/esc.c
    soes/esc_coe.c
    soes/esc_foe.c
    soes/esc_eoe.c
    soes/esc_eep.c
    soes/hal/esc_hw.c
    soes/hal/esc_hw_rp2040.c
    main.c
)

add_executable(soes_rp2040
    ${SOES_SOURCES}
)

# -----------------------------------------------------------------------------
# Include directories
# -----------------------------------------------------------------------------
target_include_directories(soes_rp2040 PRIVATE
    ${CMAKE_CURRENT_LIST_DIR}/soes
    ${CMAKE_CURRENT_LIST_DIR}/soes/include/sys/gcc
    ${CMAKE_CURRENT_LIST_DIR}/soes/hal
    ${PICO_SDK_PATH}/src/rp2_common/hardware_spi/include
)

# -----------------------------------------------------------------------------
# Link libraries
# -----------------------------------------------------------------------------
target_link_libraries(soes_rp2040
    pico_stdlib
    hardware_spi
    hardware_irq
    hardware_gpio
)

# -----------------------------------------------------------------------------
# Enable stdio over USB and UART
# -----------------------------------------------------------------------------
pico_enable_stdio_usb(soes_rp2040 1)
pico_enable_stdio_uart(soes_rp2040 0)

# -----------------------------------------------------------------------------
# Create UF2, bin, hex
# -----------------------------------------------------------------------------
pico_add_extra_outputs(soes_rp2040)
