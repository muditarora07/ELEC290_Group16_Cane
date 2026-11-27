cmake_minimum_required(VERSION 3.16)
project(smartcane CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
add_compile_options(-Wall -Wextra)

include_directories(src)

# Pure logic, no hardware: builds anywhere so the tests run on a laptop.
add_library(cane_logic STATIC
  src/fall/fall_state_machine.cpp
  src/alert/tones.cpp
  src/util/config.cpp
  src/util/log.cpp)

# Hardware code needs Linux i2c-dev, spidev, sysfs PWM and the GPIO char device, so it builds on the Pi.
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  find_package(Threads REQUIRED)
  add_executable(smartcane
    src/main.cpp
    src/drivers/imu_mpu6050.cpp
    src/drivers/buzzer_pwm.cpp
    src/drivers/button.cpp
    src/alert/alert_manager.cpp
    src/net/telegram_notifier.cpp)
  target_link_libraries(smartcane cane_logic Threads::Threads)

  add_executable(imu_logger tools/imu_logger.cpp src/drivers/imu_mpu6050.cpp)
  add_executable(cam_check tools/cam_check.cpp)
  add_executable(cam_view tools/cam_view.cpp src/drivers/camera_arducam.cpp)  # bench testing only, never in smartcane
  add_executable(tone_demo tools/tone_demo.cpp src/drivers/buzzer_pwm.cpp src/alert/tones.cpp)
endif()

enable_testing()
foreach(t imu_convert tones fall_state_machine runtime_logic)
  add_executable(test_${t} tests/test_${t}.cpp)
  target_link_libraries(test_${t} cane_logic)
  target_compile_options(test_${t} PRIVATE -UNDEBUG)  # keep asserts in Release builds
  add_test(NAME ${t} COMMAND test_${t})
endforeach()
