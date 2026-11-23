cmake_minimum_required(VERSION 3.16)
project(smartcane CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
add_compile_options(-Wall -Wextra)

include_directories(src)

# Hardware code needs Linux i2c-dev, so the app only builds on the Pi (or any Linux box).
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  add_executable(smartcane src/main.cpp src/drivers/imu_mpu6050.cpp)
  add_executable(imu_logger tools/imu_logger.cpp src/drivers/imu_mpu6050.cpp)
  add_executable(cam_check tools/cam_check.cpp)
endif()

enable_testing()
add_executable(test_imu_convert tests/test_imu_convert.cpp)
target_compile_options(test_imu_convert PRIVATE -UNDEBUG)  # keep asserts in Release builds
add_test(NAME imu_convert COMMAND test_imu_convert)
