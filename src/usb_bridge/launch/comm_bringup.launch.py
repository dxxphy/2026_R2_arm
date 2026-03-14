from launch import LaunchDescription
from launch_ros.actions import Node


def generate_launch_description():
    return LaunchDescription([
        Node(
            package='usb_bridge',
            executable='usb_bridge_node',
            name='usb_bridge_node',
            output='screen'
        )
    ]) 