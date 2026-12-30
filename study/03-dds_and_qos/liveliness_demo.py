"""Liveliness QoS demo: the lease must outlive the publisher's publish rate."""
import time
import rclpy
from rclpy.node import Node
from rclpy.qos import QoSProfile, LivelinessPolicy, ReliabilityPolicy, DurabilityPolicy
from std_msgs.msg import String

TOPIC = '/liveliness_demo'

def prof(liv, lease_s, depth=10):
    p = QoSProfile(reliability=ReliabilityPolicy.RELIABLE,
                   durability=DurabilityPolicy.VOLATILE, depth=depth)
    p.liveliness = liv
    p.liveliness_lease_duration = rclpy.time.Duration(seconds=lease_s)
    return p

def run_case(label, pub_liv, pub_lease, sub_liv, sub_lease, publish_hz=2.0, observe_s=2.5):
    received = []
    pub_node = Node('liv_pub'); sub_node = Node('liv_sub')
    pub = pub_node.create_publisher(String, TOPIC, prof(pub_liv, pub_lease))
    sub = sub_node.create_subscription(String, TOPIC,
                                        lambda m: received.append(m.data),
                                        prof(sub_liv, sub_lease))
    period = 1.0 / publish_hz
    end = time.time() + observe_s
    while time.time() < end:
        pub.publish(String(data='tick')); time.sleep(period)
        rclpy.spin_once(pub_node, timeout_sec=0.02)
        rclpy.spin_once(sub_node, timeout_sec=0.02)
    print(f'{label:58s} received {len(received)}')
    pub_node.destroy_node(); sub_node.destroy_node()

rclpy.init()
# 1. both AUTOMATIC (the default): lease follows the publish rate automatically
run_case('1  pub AUTOMATIC / sub AUTOMATIC (default)',
         LivelinessPolicy.AUTOMATIC, 0, LivelinessPolicy.AUTOMATIC, 0)
# 2. sub demands a lease LONGER than the publisher can honour -> incompatible
run_case('2  pub AUTOMATIC(lease~0.5s) / sub demands 5s lease',
         LivelinessPolicy.AUTOMATIC, 0, LivelinessPolicy.MANUAL_BY_TOPIC, 5.0)
# 3. pub MANUAL_BY_TOPIC with a long lease, sub accepts it -> compatible
run_case('3  pub MANUAL_BY_TOPIC lease=5s / sub MANUAL lease=5s',
         LivelinessPolicy.MANUAL_BY_TOPIC, 5.0, LivelinessPolicy.MANUAL_BY_TOPIC, 5.0)
rclpy.shutdown()
