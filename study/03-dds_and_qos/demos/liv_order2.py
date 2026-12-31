"""Resolve the liveliness ordering direction with MANUAL_BY_TOPIC leases."""
import time
import rclpy
from rclpy.node import Node
from rclpy.qos import QoSProfile, LivelinessPolicy, ReliabilityPolicy, DurabilityPolicy
from rclpy.time import Duration
from std_msgs.msg import String

TOPIC = '/liv_order2'

def prof(liv, lease_s):
    p = QoSProfile(reliability=ReliabilityPolicy.RELIABLE,
                   durability=DurabilityPolicy.VOLATILE, depth=10)
    p.liveliness = liv
    p.liveliness_lease_duration = Duration(seconds=lease_s)
    return p

def run(label, pub_lease, sub_lease, hz=2.0, observe=2.5):
    got = []
    pn = Node('lp'); sn = Node('ls')
    pub = pn.create_publisher(String, TOPIC, prof(LivelinessPolicy.MANUAL_BY_TOPIC, pub_lease))
    sub = sn.create_subscription(String, TOPIC, lambda m: got.append(m.data),
                                  prof(LivelinessPolicy.MANUAL_BY_TOPIC, sub_lease))
    period = 1.0 / hz
    end = time.time() + observe
    while time.time() < end:
        pub.publish(String(data='t')); time.sleep(period)
        rclpy.spin_once(pn, timeout_sec=0.02); rclpy.spin_once(sn, timeout_sec=0.02)
    print(f'{label:58s} received {len(got)}')
    pn.destroy_node(); sn.destroy_node()

rclpy.init()
run('P1  pub lease 1s  -> sub demands 10s  (offer SHORTER than demand)', 1.0, 10.0)
run('P2  pub lease 10s -> sub demands 1s   (offer LONGER than demand)',  10.0, 1.0)
run('P3  pub lease 1s  -> sub demands 1s   (equal)',                      1.0, 1.0)
rclpy.shutdown()
