import rclpy
from rclpy.node import Node
from geometry_msgs.msg import TwistStamped
from std_srvs.srv import Trigger
import math
import time

class TargetTracker(Node):
    def __init__(self):
        super().__init__('target_tracker')
        self.get_logger().info('🔍 正在扫描系统中的 Servo 唤醒服务...')
        
        # 智能搜寻服务名称
        target_service = None
        while target_service is None and rclpy.ok():
            service_names_and_types = self.get_service_names_and_types()
            for name, types in service_names_and_types:
                if 'start_servo' in name:
                    target_service = name
                    break
            if target_service is None:
                self.get_logger().info('还没找到 start_servo 服务，继续等待 1 秒...')
                time.sleep(1.0)

        self.get_logger().info(f'🎯 找到了唤醒服务: {target_service}，正在连接...')
        
        # 连接并唤醒
        self.start_servo_client = self.create_client(Trigger, target_service)
        req = Trigger.Request()
        future = self.start_servo_client.call_async(req)
        future.add_done_callback(self.start_servo_callback)

        # 发布指令
        self.servo_pub = self.create_publisher(TwistStamped, '/servo_node/delta_twist_cmds', 10)
        self.timer = self.create_timer(0.05, self.control_loop) 
        self.time_step = 0.0

    def start_servo_callback(self, future):
        try:
            response = future.result()
            if response.success:
                self.get_logger().info('🚀 成功唤醒 MoveIt Servo！开始发送正弦波运动指令！')
            else:
                self.get_logger().warning('⚠️ 唤醒 Servo 失败。')
        except Exception as e:
            self.get_logger().error(f'服务调用异常: {e}')

    def control_loop(self):
        self.time_step += 0.05
        msg = TwistStamped()
        msg.header.stamp = self.get_clock().now().to_msg()
        msg.header.frame_id = 'base_link'

        z_velocity = 0.1 * math.cos(self.time_step)

        # 将速度赋给 Z 轴
        msg.twist.linear.x = 0.0
        msg.twist.linear.y = 0.0
        msg.twist.linear.z = z_velocity
        
        # 其他姿态保持 0
        msg.twist.angular.x = 0.0
        msg.twist.angular.y = 0.0
        msg.twist.angular.z = 0.0

        # 发布指令
        self.servo_pub.publish(msg)

        # 打印日志
        self.get_logger().info(f'发送速度指令 -> Z轴: {z_velocity:.3f} m/s')

def main(args=None):
    rclpy.init(args=args)
    tracker = TargetTracker()
    try:
        rclpy.spin(tracker)
    except KeyboardInterrupt:
        pass
    finally:
        tracker.destroy_node()
        rclpy.shutdown()

if __name__ == '__main__':
    main()