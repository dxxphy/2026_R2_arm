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
#include <iostream>

namespace ares_usb_comm
{

class UsbBridgeNode : public rclcpp::Node
{
public:
    UsbBridgeNode() : Node("usb_bridge_node")
    {
        RCLCPP_INFO(this->get_logger(), "UsbBridgeNode (Bi-directional Array Mode) starting...");
        
        joint_cmd_sub_ = this->create_subscription<std_msgs::msg::Float64MultiArray>(
            "/joint_group_position_controller/commands", 10,
            std::bind(&UsbBridgeNode::joint_cmd_callback, this, std::placeholders::_1));

        joint_state_pub_ = this->create_publisher<sensor_msgs::msg::JointState>(
            "/joint_states", 10);

        if (!protocol_.connect()) {
            RCLCPP_ERROR(this->get_logger(), "Failed to connect USB device.");
        } else {
            RCLCPP_INFO(this->get_logger(), "USB connected. Ready to send and receive.");
            protocol_.register_sync_callback(std::bind(&UsbBridgeNode::sync_callback, this, std::placeholders::_1, std::placeholders::_2, std::placeholders::_3));
            
            read_timer_ = this->create_wall_timer(
                std::chrono::milliseconds(20),
                std::bind(&UsbBridgeNode::read_motor_states, this));
        }
    }

    ~UsbBridgeNode() override { protocol_.disconnect(); }

private:
    void joint_cmd_callback(const std_msgs::msg::Float64MultiArray::SharedPtr msg)
    {
        if (msg->data.size() < 4) return;
        std::array<float, 4> target_angles = {
            static_cast<float>(msg->data[0]),
            static_cast<float>(msg->data[1]),
            static_cast<float>(msg->data[2]),
            static_cast<float>(msg->data[3])
        };
        uint8_t payload[16];
        pack_float_array_be<4>(target_angles, payload);
        protocol_.send_sync(DATAID_MOTORCMD_ANGLE, payload, 16);
    }

    void sync_callback(uint16_t data_id, const uint8_t* data, size_t len) {
        if (data_id == DATAID_MOTORSTATE_ANGLE && len == 16) {
            std::array<float, 4> received_angles;
            unpack_float_array_be<4>(data, received_angles);

            std::lock_guard<std::mutex> lock(data_mutex_);
            real_j1_ = received_angles[0];
            real_j2_ = received_angles[1];
            real_j3_ = received_angles[2];
            real_j4_ = received_angles[3];
            data_received_ = true;
        }
    }

    void read_motor_states()
    {
        float real_j1 = 0.0, real_j2 = 0.0, real_j3 = 0.0, real_j4 = 0.0;
        
        {
            std::lock_guard<std::mutex> lock(data_mutex_);
            // 🌟 核心修改：移除 if (data_received_) 判断
            // 无论单片机发没发数据，我们都发布当前的缓存值 (初始为0.0)
            real_j1 = real_j1_;
            real_j2 = real_j2_;
            real_j3 = real_j3_;
            real_j4 = real_j4_;
            data_received_ = false; 
        }

        auto msg = sensor_msgs::msg::JointState();
        msg.header.stamp = this->get_clock()->now();
        msg.name = {"Joint1", "Joint2", "Joint3", "Joint4"};
        msg.position = {real_j1, real_j2, real_j3, real_j4};

        joint_state_pub_->publish(msg);
    }

    ares::Protocol protocol_{};
    rclcpp::Subscription<std_msgs::msg::Float64MultiArray>::SharedPtr joint_cmd_sub_;
    rclcpp::Publisher<sensor_msgs::msg::JointState>::SharedPtr joint_state_pub_;
    rclcpp::TimerBase::SharedPtr read_timer_;

    std::mutex data_mutex_;
    float real_j1_ = 0.0, real_j2_ = 0.0, real_j3_ = 0.0, real_j4_ = 0.0;
    bool data_received_ = false;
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