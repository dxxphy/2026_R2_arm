import rclpy
from rclpy.node import Node
from geometry_msgs.msg import TwistStamped, Point
from std_srvs.srv import Trigger
import tf2_ros
import time

class ClosedLoopTracker(Node):
    def __init__(self):
        super().__init__('closed_loop_tracker')
        
        # 1. 初始化 TF2 监听器 (用于获取机械臂末端的实时坐标)
        self.tf_buffer = tf2_ros.Buffer()
        self.tf_listener = tf2_ros.TransformListener(self.tf_buffer, self)
        
        # 2. 订阅外部发送的动态目标点
        # 你可以通过任意节点发布这个话题，或者在终端直接 pub
        self.target_subscriber = self.create_subscription(
            Point,
            '/target_position',
            self.target_callback,
            10
        )
        self.target_point = None  # 初始状态没有目标
        
        # 3. 智能搜寻并唤醒 Servo 服务
        self.get_logger().info('🔍 正在扫描系统中的 Servo 唤醒服务...')
        target_service = None
        while target_service is None and rclpy.ok():
            service_names_and_types = self.get_service_names_and_types()
            for name, types in service_names_and_types:
                if 'start_servo' in name:
                    target_service = name
                    break
            if target_service is None:
                time.sleep(1.0)

        self.get_logger().info(f'🎯 找到了唤醒服务: {target_service}，正在连接...')
        self.start_servo_client = self.create_client(Trigger, target_service)
        req = Trigger.Request()
        future = self.start_servo_client.call_async(req)
        future.add_done_callback(self.start_servo_callback)

        # 4. 初始化发布者和控制循环 (50Hz 控制频率)
        self.servo_pub = self.create_publisher(TwistStamped, '/servo_node/delta_twist_cmds', 10)
        self.timer = self.create_timer(0.02, self.control_loop) 
        
        # P控制器增益 (数值越大，追踪速度越快，但太大容易震荡)
        self.Kp = 3.0 
        # 最大线速度限制 (防止误差过大时机械臂猛冲)
        self.max_velocity = 0.8 

    def start_servo_callback(self, future):
        try:
            if future.result().success:
                self.get_logger().info('🚀 成功唤醒 Servo！等待接收 /target_position ...')
        except Exception as e:
            self.get_logger().error(f'服务调用异常: {e}')

    def target_callback(self, msg):
        """接收到新的目标点时更新"""
        self.target_point = msg
        # self.get_logger().info(f'收到新目标点: X={msg.x:.3f}, Y={msg.y:.3f}, Z={msg.z:.3f}')

    def control_loop(self):
        # 如果还没收到目标点，就按兵不动
        if self.target_point is None:
            return

        # 获取 tcp_link 相对于 base_link 的当前实时坐标
        try:
            now = rclpy.time.Time()
            trans = self.tf_buffer.lookup_transform(
                'base_link', 
                'tcp_link', 
                now)
            current_x = trans.transform.translation.x
            current_y = trans.transform.translation.translation.y if hasattr(trans.transform.translation, 'translation') else trans.transform.translation.y
            current_z = trans.transform.translation.z
        except tf2_ros.TransformException as ex:
            # 刚启动时可能还没收到 TF 树，忽略即可
            return

        # 计算空间误差 (目标点 - 当前点)
        error_x = self.target_point.x - current_x
        error_y = self.target_point.y - current_y
        error_z = self.target_point.z - current_z

        # 使用 P 控制器计算期望速度 (v = Kp * e)
        v_x = self.Kp * error_x
        v_y = self.Kp * error_y
        v_z = self.Kp * error_z

        # 限制最大速度 (安全保护机制)
        def clamp(val, min_val, max_val):
            return max(min_val, min(val, max_val))
            
        v_x = clamp(v_x, -self.max_velocity, self.max_velocity)
        v_y = clamp(v_y, -self.max_velocity, self.max_velocity)
        v_z = clamp(v_z, -self.max_velocity, self.max_velocity)

        # 构造 TwistStamped 消息发送给 Servo
        msg = TwistStamped()
        msg.header.stamp = self.get_clock().now().to_msg()
        msg.header.frame_id = 'base_link'

        msg.twist.linear.x = v_x
        msg.twist.linear.y = v_y
        msg.twist.linear.z = v_z
        
        # 姿态角速度全部为0 (因为 config 里配置了忽略它们)
        msg.twist.angular.x = 0.0
        msg.twist.angular.y = 0.0
        msg.twist.angular.z = 0.0

        self.servo_pub.publish(msg)

def main(args=None):
    rclpy.init(args=args)
    tracker = ClosedLoopTracker()
    try:
        rclpy.spin(tracker)
    except KeyboardInterrupt:
        pass
    finally:
        tracker.destroy_node()
        rclpy.shutdown()

if __name__ == '__main__':
    main()
