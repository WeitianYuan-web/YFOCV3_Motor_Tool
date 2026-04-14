cmake_minimum_required(VERSION 3.22)

project(BXI_Hand_Motor_Bootloader C ASM)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS ON)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE "Debug")
endif()

set(CMAKE_EXPORT_COMPILE_COMMANDS TRUE)

message("Bootloader build type: ${CMAKE_BUILD_TYPE}")

enable_language(C ASM)

set(BL_ROOT ${CMAKE_CURRENT_SOURCE_DIR})
set(PARENT_ROOT ${CMAKE_CURRENT_SOURCE_DIR}/..)

set(MX_Defines_Syms
    USE_HAL_DRIVER
    STM32G431xx
    BOOTLOADER_BUILD=1
    COMM_MIRROR_TO_RTT=0
    $<$<CONFIG:Debug>:DEBUG>
)

set(MX_Include_Dirs
    ${BL_ROOT}/Core/Inc
    ${PARENT_ROOT}/Core/Inc
    ${PARENT_ROOT}/Drivers/STM32G4xx_HAL_Driver/Inc
    ${PARENT_ROOT}/Drivers/STM32G4xx_HAL_Driver/Inc/Legacy
    ${PARENT_ROOT}/Drivers/CMSIS/Device/ST/STM32G4xx/Include
    ${PARENT_ROOT}/Drivers/CMSIS/Include
    ${PARENT_ROOT}/App/Comm
)

set(STM32_Drivers_Src
    ${PARENT_ROOT}/Core/Src/system_stm32g4xx.c
    ${PARENT_ROOT}/Drivers/STM32G4xx_HAL_Driver/Src/stm32g4xx_hal.c
    ${PARENT_ROOT}/Drivers/STM32G4xx_HAL_Driver/Src/stm32g4xx_hal_rcc.c
    ${PARENT_ROOT}/Drivers/STM32G4xx_HAL_Driver/Src/stm32g4xx_hal_rcc_ex.c
    ${PARENT_ROOT}/Drivers/STM32G4xx_HAL_Driver/Src/stm32g4xx_hal_flash.c
    ${PARENT_ROOT}/Drivers/STM32G4xx_HAL_Driver/Src/stm32g4xx_hal_flash_ex.c
    ${PARENT_ROOT}/Drivers/STM32G4xx_HAL_Driver/Src/stm32g4xx_hal_flash_ramfunc.c
    ${PARENT_ROOT}/Drivers/STM32G4xx_HAL_Driver/Src/stm32g4xx_hal_gpio.c
    ${PARENT_ROOT}/Drivers/STM32G4xx_HAL_Driver/Src/stm32g4xx_hal_exti.c
    ${PARENT_ROOT}/Drivers/STM32G4xx_HAL_Driver/Src/stm32g4xx_hal_dma.c
    ${PARENT_ROOT}/Drivers/STM32G4xx_HAL_Driver/Src/stm32g4xx_hal_dma_ex.c
    ${PARENT_ROOT}/Drivers/STM32G4xx_HAL_Driver/Src/stm32g4xx_hal_pwr.c
    ${PARENT_ROOT}/Drivers/STM32G4xx_HAL_Driver/Src/stm32g4xx_hal_pwr_ex.c
    ${PARENT_ROOT}/Drivers/STM32G4xx_HAL_Driver/Src/stm32g4xx_hal_cortex.c
    ${PARENT_ROOT}/Drivers/STM32G4xx_HAL_Driver/Src/stm32g4xx_hal_uart.c
    ${PARENT_ROOT}/Drivers/STM32G4xx_HAL_Driver/Src/stm32g4xx_hal_uart_ex.c
)

set(BL_Application_Src
    ${BL_ROOT}/Core/Src/main.c
    ${BL_ROOT}/Core/Src/stm32g4xx_it.c
    ${BL_ROOT}/Core/Src/boot_jump.c
    ${PARENT_ROOT}/Core/Src/boot_iap_request.c
    ${PARENT_ROOT}/Core/Src/gpio.c
    ${PARENT_ROOT}/Core/Src/usart.c
    ${PARENT_ROOT}/Core/Src/stm32g4xx_hal_msp.c
    ${PARENT_ROOT}/Core/Src/sysmem.c
    ${PARENT_ROOT}/Core/Src/syscalls.c
    ${PARENT_ROOT}/startup_stm32g431xx.s
    ${PARENT_ROOT}/App/Comm/phy_uart.c
    ${PARENT_ROOT}/App/Comm/transport.c
    ${PARENT_ROOT}/App/Comm/protocol.c
)

add_library(stm32cubemx_bl INTERFACE)
target_include_directories(stm32cubemx_bl INTERFACE ${MX_Include_Dirs})
target_compile_definitions(stm32cubemx_bl INTERFACE ${MX_Defines_Syms})

add_library(STM32_Drivers OBJECT)
target_sources(STM32_Drivers PRIVATE ${STM32_Drivers_Src})
target_link_libraries(STM32_Drivers PUBLIC stm32cubemx_bl)

add_executable(${CMAKE_PROJECT_NAME})
target_sources(${CMAKE_PROJECT_NAME} PRIVATE ${BL_Application_Src})
target_link_libraries(${CMAKE_PROJECT_NAME}
    STM32_Drivers
    ${TOOLCHAIN_LINK_LIBRARIES}
)

list(REMOVE_ITEM CMAKE_C_IMPLICIT_LINK_LIBRARIES ob)

set_target_properties(${CMAKE_PROJECT_NAME} PROPERTIES ADDITIONAL_CLEAN_FILES ${CMAKE_PROJECT_NAME}.map)

if((CMAKE_C_STANDARD EQUAL 90) OR (CMAKE_C_STANDARD EQUAL 99))
    message(FATAL_ERROR "Generated code requires C11 or higher")
endif()
