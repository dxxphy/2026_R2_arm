import os
from launch import LaunchDescription
from launch_ros.actions import Node
from ament_index_python.packages import get_package_share_directory
from moveit_configs_utils import MoveItConfigsBuilder
import yaml

def load_yaml(package_name, file_path):
    package_path = get_package_share_directory(package_name)
    absolute_file_path = os.path.join(package_path, file_path)
    try:
        with open(absolute_file_path, 'r') as file:
            return yaml.safe_load(file)
    except EnvironmentError:
        return None

def generate_launch_description():
    # 1. 加载 MoveIt 配置 (⚠️把 'arm_moveit_config' 替换为你 Setup Assistant 生成的包名)
    moveit_config = MoveItConfigsBuilder("arm_moveit_config", package_name="arm_moveit_config").to_moveit_configs()

    # 2. 加载我们的 Servo 配置文件
    servo_yaml = load_yaml('arm_servo_control', 'config/servo_config.yaml')
    servo_params = {'moveit_servo': servo_yaml['moveit_servo']}

# 3. 配置 Servo 节点 (C++ 核心节点)
    servo_node = Node(
        package='moveit_servo',
        executable='servo_node_main',
        name='servo_node',                 # 🌟 新增这一行：强制命名节点
        parameters=[
            servo_params,
            moveit_config.robot_description,
            moveit_config.robot_description_semantic,
            moveit_config.robot_description_kinematics,
        ],
        output='screen',
    )

    # 4. 配置我们自己写的 Python 目标追踪节点
    tracker_node = Node(
        package='arm_servo_control',
        executable='realtime_tracker',
        output='screen',
    )

    return LaunchDescription([
        servo_node,
        tracker_node
    ])