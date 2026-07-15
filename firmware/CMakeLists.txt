cmake_minimum_required(VERSION 3.22)
project(robot_arm_f103 C ASM)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_EXECUTABLE_SUFFIX ".elf")

set(CPU_FLAGS -mcpu=cortex-m3 -mthumb)
set(COMMON_FLAGS ${CPU_FLAGS} -ffunction-sections -fdata-sections -fno-common)

set(APP_SOURCES
    Core/Src/main.c
    Core/Src/stm32f1xx_hal_msp.c
    Core/Src/stm32f1xx_it.c
    Core/Src/kinematics.c
    Core/Src/servo_control.c
    Core/Src/sensors.c
    Core/Src/robot_control.c
    Core/Src/protocol.c
    Core/Src/app_tasks.c
    Core/Src/syscalls.c
)

set(HAL_SOURCES
    vendor/Drivers/CMSIS/Device/ST/STM32F1xx/Source/Templates/system_stm32f1xx.c
    vendor/Drivers/STM32F1xx_HAL_Driver/Src/stm32f1xx_hal.c
    vendor/Drivers/STM32F1xx_HAL_Driver/Src/stm32f1xx_hal_adc.c
    vendor/Drivers/STM32F1xx_HAL_Driver/Src/stm32f1xx_hal_adc_ex.c
    vendor/Drivers/STM32F1xx_HAL_Driver/Src/stm32f1xx_hal_cortex.c
    vendor/Drivers/STM32F1xx_HAL_Driver/Src/stm32f1xx_hal_dma.c
    vendor/Drivers/STM32F1xx_HAL_Driver/Src/stm32f1xx_hal_exti.c
    vendor/Drivers/STM32F1xx_HAL_Driver/Src/stm32f1xx_hal_flash.c
    vendor/Drivers/STM32F1xx_HAL_Driver/Src/stm32f1xx_hal_flash_ex.c
    vendor/Drivers/STM32F1xx_HAL_Driver/Src/stm32f1xx_hal_gpio.c
    vendor/Drivers/STM32F1xx_HAL_Driver/Src/stm32f1xx_hal_gpio_ex.c
    vendor/Drivers/STM32F1xx_HAL_Driver/Src/stm32f1xx_hal_pwr.c
    vendor/Drivers/STM32F1xx_HAL_Driver/Src/stm32f1xx_hal_rcc.c
    vendor/Drivers/STM32F1xx_HAL_Driver/Src/stm32f1xx_hal_rcc_ex.c
    vendor/Drivers/STM32F1xx_HAL_Driver/Src/stm32f1xx_hal_tim.c
    vendor/Drivers/STM32F1xx_HAL_Driver/Src/stm32f1xx_hal_tim_ex.c
    vendor/Drivers/STM32F1xx_HAL_Driver/Src/stm32f1xx_hal_uart.c
)

set(FREERTOS_ROOT vendor/Middlewares/Third_Party/FreeRTOS/Source)
set(FREERTOS_SOURCES
    ${FREERTOS_ROOT}/list.c
    ${FREERTOS_ROOT}/queue.c
    ${FREERTOS_ROOT}/tasks.c
    ${FREERTOS_ROOT}/portable/GCC/ARM_CM3/port.c
    ${FREERTOS_ROOT}/portable/MemMang/heap_4.c
)

add_executable(${PROJECT_NAME}
    ${APP_SOURCES}
    ${HAL_SOURCES}
    ${FREERTOS_SOURCES}
    Startup/startup_stm32f103xb.s
)

target_include_directories(${PROJECT_NAME} PRIVATE
    Core/Inc
    vendor/Drivers/CMSIS/Include
    vendor/Drivers/CMSIS/Device/ST/STM32F1xx/Include
    vendor/Drivers/STM32F1xx_HAL_Driver/Inc
    ${FREERTOS_ROOT}/include
    ${FREERTOS_ROOT}/portable/GCC/ARM_CM3
)

target_compile_definitions(${PROJECT_NAME} PRIVATE USE_HAL_DRIVER STM32F103xB)
target_compile_options(${PROJECT_NAME} PRIVATE ${COMMON_FLAGS} -Wall -Wextra -Wshadow -Wdouble-promotion)
target_link_options(${PROJECT_NAME} PRIVATE
    ${CPU_FLAGS}
    -T${CMAKE_CURRENT_SOURCE_DIR}/linker/STM32F103C8Tx_FLASH.ld
    --specs=nano.specs
    --specs=nosys.specs
    -Wl,--gc-sections
    -Wl,--no-warn-rwx-segments
    -Wl,-Map=${CMAKE_BINARY_DIR}/${PROJECT_NAME}.map
    -Wl,--print-memory-usage
)
target_link_libraries(${PROJECT_NAME} PRIVATE m)

add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
    COMMAND ${CMAKE_OBJCOPY} -O ihex $<TARGET_FILE:${PROJECT_NAME}> ${CMAKE_BINARY_DIR}/${PROJECT_NAME}.hex
    COMMAND ${CMAKE_OBJCOPY} -O binary $<TARGET_FILE:${PROJECT_NAME}> ${CMAKE_BINARY_DIR}/${PROJECT_NAME}.bin
    COMMAND ${CMAKE_SIZE} $<TARGET_FILE:${PROJECT_NAME}>
    COMMENT "Generating HEX/BIN and reporting image size"
)
