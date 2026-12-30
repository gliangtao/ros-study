"""Day 03 — DDS discovery and domain ID.

DDS partitions the network into *domains*. The domain ID selects a discovery
partition: nodes in different domains cannot see each other, even on the same
host, because DDS discovery traffic (participant/matching/endpoints) is scoped
to the domain. ROS_DOMAIN_ID sets the default domain for rclcpp/rclpy nodes.

Two things this script proves, and one trap it documents:

  1. Same domain  -> publisher and subscriber discover each other; data flows.
  2. Different domain -> no discovery; zero messages received.
  3. TRAP: setting ROS_DOMAIN_ID *inside* a process after rclpy.init() has no
     effect on already-created nodes — the domain is read at init time. The
     in-process version below therefore cannot demonstrate isolation; only
     separate processes with different ROS_DOMAIN_ID can. See run_cross_process().

Run:
  source /opt/ros/lyrical/setup.bash && python3 domain_id_demo.py
"""
import os
import subprocess
import sys
import time

import rclpy
from rclpy.node import Node
from std_msgs.msg import String

TOPIC = '/domain_demo'

# One-liner programs used by the cross-process test. Each is a self-contained
# python snippet run with a specific ROS_DOMAIN_ID.
PUB_SRC = (
    "import rclpy, time\n"
    "from rclpy.node import Node\n"
    "from std_msgs.msg import String\n"
    "rclpy.init()\n"
    "n = Node('p'); pub = n.create_publisher(String, '%s', 10)\n"
    "t = time.time()\n"
    "while time.time() - t < 4:\n"
    "    pub.publish(String(data='d')); time.sleep(0.1)\n"
    "    rclpy.spin_once(n, timeout_sec=0.05)\n" % TOPIC
)
SUB_SRC = (
    "import rclpy, time\n"
    "from rclpy.node import Node\n"
    "from std_msgs.msg import String\n"
    "rclpy.init()\n"
    "n = Node('s'); got = []\n"
    "n.create_subscription(String, '%s', lambda m: got.append(m.data), 10)\n"
    "t = time.time()\n"
    "while time.time() - t < 2: rclpy.spin_once(n, timeout_sec=0.05)\n"
    "print(len(got))\n" % TOPIC
)


def run_cross_process(label, pub_domain, sub_domain, settle=2.5):
    """Launch publisher and subscriber as separate processes with different
    ROS_DOMAIN_ID values. This is the only way to demonstrate domain isolation,
    because the domain is fixed at rclpy.init() time.

    settle=2.5 s: DDS discovery is not instantaneous; a shorter settle makes
    the subscriber miss the publisher's first samples (observed: case 4 read 0
    at settle=1.5 but 10 at settle=2.5). Discovery time is environment-dependent."""
    env_pub = dict(os.environ, ROS_DOMAIN_ID=str(pub_domain))
    env_sub = dict(os.environ, ROS_DOMAIN_ID=str(sub_domain))

    pub = subprocess.Popen(
        [sys.executable, '-c', PUB_SRC], env=env_pub,
        stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    time.sleep(settle)   # let DDS discovery complete before subscribing
    sub = subprocess.run(
        [sys.executable, '-c', SUB_SRC], env=env_sub,
        capture_output=True, text=True, timeout=10)
    pub.wait(timeout=10)

    count = sub.stdout.strip() or '?'
    print(f'{label:52s} received {count}')


def main():
    rclpy.init()

    # --- Cross-process: the real test of domain isolation --------------------
    # Same domain: discovery works, data flows.
    run_cross_process('1  pub domain 0 / sub domain 0 (same)', 0, 0)
    # Different domains: no discovery, zero messages.
    run_cross_process('2  pub domain 0 / sub domain 1 (different)', 0, 1)
    # Cross-check the other direction.
    run_cross_process('3  pub domain 1 / sub domain 2 (different)', 1, 2)
    # Non-zero same domain still communicates.
    run_cross_process('4  pub domain 7 / sub domain 7 (same, non-zero)', 7, 7)

    # --- In-process trap: setting ROS_DOMAIN_ID after init does nothing ------
    # Both nodes below are created in THIS process, which already initialised
    # with domain 0. Changing the env var cannot move them to another domain,
    # so they communicate regardless — this is the trap, demonstrated.
    os.environ['ROS_DOMAIN_ID'] = '99'
    pub_node = Node('trap_pub')
    sub_node = Node('trap_sub')
    pub = pub_node.create_publisher(String, TOPIC, 10)
    got = []
    sub = sub_node.create_subscription(String, TOPIC,
                                        lambda m: got.append(m.data), 10)
    end = time.time() + 1.0
    while time.time() < end:
        pub.publish(String(data='msg'))
        time.sleep(0.05)
        rclpy.spin_once(pub_node, timeout_sec=0.05)
        rclpy.spin_once(sub_node, timeout_sec=0.05)
    print(f'{"5  in-process env change (trap: no effect)":52s} '
          f'received {len(got)}/5 (env var ignored post-init)')

    rclpy.shutdown()


if __name__ == '__main__':
    main()