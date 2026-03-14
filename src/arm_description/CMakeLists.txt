cmake_minimum_required(VERSION 3.8)
project(arm_description)

if(CMAKE_COMPILER_IS_GNUCXX OR CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  add_compile_options(-Wall -Wextra -Wpedantic)
endif()

# 寻找 ROS 2 的 ament 构建工具
find_package(ament_cmake REQUIRED)

# 将你的模型文件和 URDF 文件安装到 ROS 2 的共享目录中
# 注意：如果你的包里还有 launch 文件夹，请在下面加上 launch
install(
  DIRECTORY meshes urdf
  DESTINATION share/${PROJECT_NAME}
)

ament_package()
