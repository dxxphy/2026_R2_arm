#include "rclcpp/rclcpp.hpp"
#include "std_msgs/msg/float64_multi_array.hpp"
#include "sensor_msgs/msg/joint_state.hpp"

#include "ares_protocol.hpp"
#include "ares_usb_comm/helpers.hpp"

#include <array>
#include <mutex>
#include <vector>
#include <chrono> 
#include <thread> 

// ----------------- 协议定义 (已修复大小端反转 Bug) -----------------
static const uint16_t DATAID_SET_JOINT1_POS = 0x0103; 
static const uint16_t DATAID_SET_JOINT2_POS = 0x0203; 
static const uint16_t DATAID_SET_JOINT3_POS = 0x0303; 
static const uint16_t DATAID_SET_JOINT4_POS = 0x0403; 

// 假设下位机上传数据的 ID 定义 (你需要根据实际协议修改)
static const uint16_t DATAID_GET_ALL_JOINTS = 0x0503; 
// -------------------------------------------------------------------

namespace ares_usb_comm
{

class UsbBridgeNode : public rclcpp::Node
{
public:
    UsbBridgeNode() : Node("usb_bridge_node")
    {
        RCLCPP_INFO(this->get_logger(), "UsbBridgeNode (Bi-directional) starting...");
        
        // 1. 订阅控制器发来的目标角度 (PC -> 电机)
        joint_cmd_sub_ = this->create_subscription<std_msgs::msg::Float64MultiArray>(
            "/joint_group_position_controller/commands", 10,
            std::bind(&UsbBridgeNode::joint_cmd_callback, this, std::placeholders::_1));

        // 2. 🌟 新增：创建发布者，向 ROS 2 系统发布电机的真实角度 (电机 -> PC)
        joint_state_pub_ = this->create_publisher<sensor_msgs::msg::JointState>(
            "/joint_states", 10);

        if (!protocol_.connect()) {
            RCLCPP_ERROR(this->get_logger(), "Failed to connect USB device.");
        } else {
            RCLCPP_INFO(this->get_logger(), "USB connected. Ready to send and receive.");
            
            // 3. 🌟 新增：创建一个定时器，高频读取下位机数据并发布 (例如 50Hz = 20ms)
            // 如果你的 protocol_ 是基于回调(Callback)被动接收的，可以把定时器里的逻辑移到你的回调函数中
            read_timer_ = this->create_wall_timer(
                std::chrono::milliseconds(20),
                std::bind(&UsbBridgeNode::read_motor_states, this));
        }
    }

    ~UsbBridgeNode() override
    {
        protocol_.disconnect();
    }

private:
    void pack_float(float value, uint8_t *dst)
    {
        const uint8_t *bytes = reinterpret_cast<const uint8_t *>(&value);
        dst[0] = bytes[0]; dst[1] = bytes[1]; dst[2] = bytes[2]; dst[3] = bytes[3];
    }

    // ========== 下发命令部分 (PC -> 电机) ==========
    void joint_cmd_callback(const std_msgs::msg::Float64MultiArray::SharedPtr msg)
    {
        if (msg->data.size() < 4) return;

        float j1 = static_cast<float>(msg->data[0]);
        float j2 = static_cast<float>(msg->data[1]);
        float j3 = static_cast<float>(msg->data[2]);
        float j4 = static_cast<float>(msg->data[3]);
        uint8_t payload[4];

        // 发送 J1
        pack_float(j1, payload);
        protocol_.send_sync(DATAID_SET_JOINT1_POS, payload, 4);
        std::this_thread::sleep_for(std::chrono::milliseconds(2));

        // 发送 J2
        pack_float(j2, payload);
        protocol_.send_sync(DATAID_SET_JOINT2_POS, payload, 4);
        std::this_thread::sleep_for(std::chrono::milliseconds(2));

        // 发送 J3
        pack_float(j3, payload);
        protocol_.send_sync(DATAID_SET_JOINT3_POS, payload, 4);
        std::this_thread::sleep_for(std::chrono::milliseconds(2));

        // 发送 J4
        pack_float(j4, payload);
        protocol_.send_sync(DATAID_SET_JOINT4_POS, payload, 4);
    }

    // ========== 🌟 新增：读取反馈部分 (电机 -> PC) ==========
    void read_motor_states()
    {
        // 1. 从你的自定义协议层获取 4 个电机的实际角度 (弧度制)
        // 注意：这里需要你替换成你实际读取 ares_protocol 的 API 函数！
        float real_j1 = 0.0, real_j2 = 0.0, real_j3 = 0.0, real_j4 = 0.0;
        
        // 【伪代码】请替换为你的实际读取逻辑：
        // bool success = protocol_.register_sync_callback(real_j1, real_j2, real_j3, real_j4);
        bool success = true; // 假设读取成功

        if (success) {
            // 2. 构造标准的 JointState 消息
            auto msg = sensor_msgs::msg::JointState();
            
            // 打上当前系统的时间戳 (TF 树极其依赖这个时间戳！)
            msg.header.stamp = this->get_clock()->now();
            
            // 填入电机名字 (⚠️ 必须和 URDF 中的 joint name 完全一模一样！)
            msg.name = {"Joint1", "Joint2", "Joint3", "Joint4"};
            
            // 填入读取到的实际角度 (必须是 double 类型的弧度值)
            msg.position = {real_j1, real_j2, real_j3, real_j4};
            
            // 如果你的电机能反馈真实速度，还可以填入速度
            // msg.velocity = {vel1, vel2, vel3, vel4};

            // 3. 发布到 ROS 2 系统中
            joint_state_pub_->publish(msg);
        }
    }

    ares::Protocol protocol_{};
    rclcpp::Subscription<std_msgs::msg::Float64MultiArray>::SharedPtr joint_cmd_sub_;
    
    // 🌟 新增的发布者和定时器
    rclcpp::Publisher<sensor_msgs::msg::JointState>::SharedPtr joint_state_pub_;
    rclcpp::TimerBase::SharedPtr read_timer_;
};

} // namespace ares_usb_comm

int main(int argc, char **argv)
{
    rclcpp::init(argc, argv);
    auto node = std::make_shared<ares_usb_comm::UsbBridgeNode>();
    rclcpp::spin(node);
    rclcpp::shutdown();
    return 0;
}