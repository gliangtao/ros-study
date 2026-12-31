"""Final isolation: does pub_kind >= sub_kind gate matching, holding lease ok?

  F1  pub MANUAL_BY_TOPIC lease 1s / sub MANUAL_BY_TOPIC lease 10s  -> expect 5 (kind same, lease ok)
  F2  pub MANUAL_BY_TOPIC lease 1s / sub MANUAL_BY_TOPIC lease 1s   -> expect 5 (equal)
  F3  pub AUTOMATIC lease 1s      / sub MANUAL_BY_TOPIC lease 10s   -> ? (kind differs, lease ok)
  F4  pub MANUAL_BY_TOPIC lease 1s/ sub AUTOMATIC lease 10s          -> ? (kind differs, lease ok)
"""
import time
import rclpy
from rclpy.node import Node
from rclpy.qos import QoSProfile, LivelinessPolicy, ReliabilityPolicy, DurabilityPolicy
from rclpy.time import Duration
from std_msgs.msg import String

TOPIC = '/kind_final'

def prof(liv, lease_s):
    p = QoSProfile(reliability=ReliabilityPolicy.RELIABLE,
                   durability=DurabilityPolicy.VOLATILE, depth=10)
    p.liveliness = liv
    p.liveliness_lease_duration = Duration(seconds=lease_s)
    return p

def run(label, pub_kind, pub_lease, sub_kind, sub_lease, hz=2.0, observe=2.5):
    got = []
    pn = Node('kp'); sn = Node('ks')
    pub = pn.create_publisher(String, TOPIC, prof(pub_kind, pub_lease))
    sub = sn.create_subscription(String, TOPIC, lambda m: got.append(m.data),
                                  prof(sub_kind, sub_lease))
    period = 1.0 / hz
    end = time.time() + observe
    while time.time() < end:
        pub.publish(String(data='t')); time.sleep(period)
        rclpy.spin_once(pn, timeout_sec=0.02); rclpy.spin_once(sn, timeout_sec=0.02)
    print(f'{label:64s} received {len(got)}')
    pn.destroy_node(); sn.destroy_node()

A = LivelinessPolicy.AUTOMATIC
M = LivelinessPolicy.MANUAL_BY_TOPIC

rclpy.init()
run('F1  pub MANUAL 1s / sub MANUAL 10s (kind same, lease ok)', M, 1.0, M, 10.0)
run('F2  pub MANUAL 1s / sub MANUAL 1s  (equal)',                M, 1.0, M, 1.0)
run('F3  pub AUTO 1s     / sub MANUAL 10s (kind differs, lease ok)', A, 1.0, M, 10.0)
run('F4  pub MANUAL 1s   / sub AUTO 10s     (kind differs, lease ok)', M, 1.0, A, 10.0)
rclpy.shutdown()
