"""Does the liveliness KIND affect matching, independently of the lease?

Test all kind pairs at EQUAL lease (1s), so the lease condition is satisfied
and any mismatch must come from the kind:
  K1  pub AUTOMATIC          / sub AUTOMATIC           (same)
  K2  pub AUTOMATIC          / sub MANUAL_BY_TOPIC      (pub kind < sub kind?)
  K3  pub MANUAL_BY_TOPIC    / sub AUTOMATIC            (pub kind > sub kind?)
  K4  pub MANUAL_BY_TOPIC    / sub MANUAL_BY_TOPIC      (same)
  K5  pub MANUAL_BY_PARTICIPANT / sub MANUAL_BY_TOPIC
If every pair connects, kind does NOT gate matching in this middleware and the
">=" claim is wrong. If some fail, kind does gate and the claim needs checking.
"""
import time
import rclpy
from rclpy.node import Node
from rclpy.qos import QoSProfile, LivelinessPolicy, ReliabilityPolicy, DurabilityPolicy
from rclpy.time import Duration
from std_msgs.msg import String

TOPIC = '/kind_order'

def prof(liv, lease_s=1.0):
    p = QoSProfile(reliability=ReliabilityPolicy.RELIABLE,
                   durability=DurabilityPolicy.VOLATILE, depth=10)
    p.liveliness = liv
    p.liveliness_lease_duration = Duration(seconds=lease_s)
    return p

def run(label, pub_kind, sub_kind, lease=1.0, hz=2.0, observe=2.5):
    got = []
    pn = Node('kp'); sn = Node('ks')
    pub = pn.create_publisher(String, TOPIC, prof(pub_kind, lease))
    sub = sn.create_subscription(String, TOPIC, lambda m: got.append(m.data),
                                  prof(sub_kind, lease))
    period = 1.0 / hz
    end = time.time() + observe
    while time.time() < end:
        pub.publish(String(data='t')); time.sleep(period)
        rclpy.spin_once(pn, timeout_sec=0.02); rclpy.spin_once(sn, timeout_sec=0.02)
    print(f'{label:62s} received {len(got)}')
    pn.destroy_node(); sn.destroy_node()

A = LivelinessPolicy.AUTOMATIC
M = LivelinessPolicy.MANUAL_BY_TOPIC
P = LivelinessPolicy.MANUAL_BY_TOPIC  # rclpy has no MANUAL_BY_PARTICIPANT

rclpy.init()
run('K1  pub AUTOMATIC        / sub AUTOMATIC',            A, A)
run('K2  pub AUTOMATIC        / sub MANUAL_BY_TOPIC',      A, M)
run('K3  pub MANUAL_BY_TOPIC  / sub AUTOMATIC',            M, A)
run('K4  pub MANUAL_BY_TOPIC  / sub MANUAL_BY_TOPIC',      M, M)
run('K5  pub MANUAL_BY_TOPIC    / sub MANUAL_BY_TOPIC (dup)',  P, M)
run('K6  pub BEST_AVAILABLE     / sub MANUAL_BY_TOPIC',      LivelinessPolicy.BEST_AVAILABLE, M)
rclpy.shutdown()
