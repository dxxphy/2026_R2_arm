#include "rclcpp/rclcpp.hpp"
#include "std_msgs/msg/float64_multi_array.hpp"

#include "ares_protocol.hpp"
#include "ares_usb_comm/helpers.hpp"

#include <array>
#include <mutex>
#include <vector>
#include <chrono> 
#include <thread> 

// ----------------- 协议定义 (已修复大小端反转 Bug) -----------------
// 注意：由于 ARES 协议传输时会发生 16 位 ID 的字节序反转
// 下位机注册的是 0x0301，此处 PC 端必须反写为 0x0103 才能在底层对齐！
static const uint16_t DATAID_SET_JOINT1_POS = 0x0103; // 对应下位机 0x0301
static const uint16_t DATAID_SET_JOINT2_POS = 0x0203; // 对应下位机 0x0302
static const uint16_t DATAID_SET_JOINT3_POS = 0x0303; // 对应下位机 0x0303 (回文数)
static const uint16_t DATAID_SET_JOINT4_POS = 0x0403; // 对应下位机 0x0304
// -------------------------------------------------------------------

namespace ares_usb_comm
{

class UsbBridgeNode : public rclcpp::Node
{
public:
    UsbBridgeNode() : Node("usb_bridge_node")
    {
        RCLCPP_INFO(this->get_logger(), "UsbBridgeNode (Byte-swap Fixed) starting...");
        
        joint_cmd_sub_ = this->create_subscription<std_msgs::msg::Float64MultiArray>(
            "/joint_group_position_controller/commands", 10,
            std::bind(&UsbBridgeNode::joint_cmd_callback, this, std::placeholders::_1));

        if (!protocol_.connect()) {
            RCLCPP_ERROR(this->get_logger(), "Failed to connect USB device.");
        } else {
            RCLCPP_INFO(this->get_logger(), "USB connected. Ready to send.");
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

    void joint_cmd_callback(const std_msgs::msg::Float64MultiArray::SharedPtr msg)
    {
        if (msg->data.size() < 4) return;

        float j1 = static_cast<float>(msg->data[0]);
        float j2 = static_cast<float>(msg->data[1]);
        float j3 = static_cast<float>(msg->data[2]);
        float j4 = static_cast<float>(msg->data[3]);
        uint8_t payload[4];

        // 打印正在发送的数据，方便终端监控
        RCLCPP_INFO(this->get_logger(), "Sending -> J1:%.2f J2:%.2f J3:%.2f J4:%.2f", j1, j2, j3, j4);

        // 发送 J1，睡 5 毫秒缓解缓冲区压力
        pack_float(j1, payload);
        protocol_.send_sync(DATAID_SET_JOINT1_POS, payload, 4);
        std::this_thread::sleep_for(std::chrono::milliseconds(5));

        // 发送 J2，睡 5 毫秒
        pack_float(j2, payload);
        protocol_.send_sync(DATAID_SET_JOINT2_POS, payload, 4);
        std::this_thread::sleep_for(std::chrono::milliseconds(5));

        // 发送 J3，睡 5 毫秒
        pack_float(j3, payload);
        protocol_.send_sync(DATAID_SET_JOINT3_POS, payload, 4);
        std::this_thread::sleep_for(std::chrono::milliseconds(5));

        // 发送 J4
        pack_float(j4, payload);
        protocol_.send_sync(DATAID_SET_JOINT4_POS, payload, 4);
    }

    ares::Protocol protocol_{};
    rclcpp::Subscription<std_msgs::msg::Float64MultiArray>::SharedPtr joint_cmd_sub_;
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