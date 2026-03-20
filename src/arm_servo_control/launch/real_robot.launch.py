import os
from launch import LaunchDescription
from launch_ros.actions import Node
from ament_index_python.packages import get_package_share_directory
from moveit_configs_utils import MoveItConfigsBuilder

def generate_launch_description():
    # 1. 加载 MoveIt 配置信息
    # ⚠️ 请确保 "arm_moveit_config" 是你实际的 MoveIt 配置包名
    moveit_config = (
        MoveItConfigsBuilder("arm_moveit_config", package_name="arm_moveit_config")
        .robot_description()
        .robot_description_semantic()
        .robot_description_kinematics()
        .planning_pipelines(pipelines=["ompl"])
        .trajectory_execution(file_path="config/moveit_controllers.yaml")
        .planning_scene_monitor(publish_robot_description=True, publish_robot_description_semantic=True)
        .to_moveit_configs()
    )

    # 2. 启动 TF 广播器 (将 JointStates 转为 3D 坐标)
    rsp_node = Node(
        package='robot_state_publisher',
        executable='robot_state_publisher',
        output='screen',
        parameters=[moveit_config.robot_description],
    )

    # 3. 🌟 新增：启动 MoveGroup 大脑节点 (解决 RViz 报错)
    move_group_node = Node(
        package="moveit_ros_move_group",
        executable="move_group",
        output="screen",
        parameters=[
            moveit_config.to_dict(),
            {"use_sim_time": False},
        ],
    )

    # 4. 启动 RViz 可视化界面
    rviz_config_file = os.path.join(
        get_package_share_directory('arm_moveit_config'),
        'config', 'moveit.rviz'
    )
    rviz_node = Node(
        package='rviz2',
        executable='rviz2',
        name='rviz2',
        output='screen',
        arguments=['-d', rviz_config_file],
        parameters=[
            moveit_config.robot_description,
            moveit_config.robot_description_semantic,
            moveit_config.robot_description_kinematics,
        ],
    )

    # 5. 启动底层的 USB 真机通信节点
    usb_bridge_node = Node(
        package='usb_bridge', # 替换为你的实际包名
        executable='usb_bridge_node',
        output='screen',
    )

    return LaunchDescription([
        rsp_node,
        move_group_node,
        rviz_node,
        usb_bridge_node,
    ])