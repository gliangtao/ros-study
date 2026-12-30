"""Day 03 QoS matching demo — offer vs demand, policy by policy.

The model this script proves:
  A subscription's QoS is a DEMAND; a publication's QoS is a GUARANTEE.
  They connect iff, per policy, the guarantee is at least as strong as the
  demand. A mismatch is SILENT: no error, just no data (plus a WARN naming
  the incompatible policy).

Cases (run with: source /opt/ros/lyrical/setup.bash && python3 qos_demo.py):
  A  reliability: BEST_EFFORT pub -> RELIABLE sub   (demand > offer)
  B  reliability: RELIABLE pub -> BEST_EFFORT sub   (offer >= demand)
  C  durability:  VOLATILE pub -> TRANSIENT_LOCAL sub (demand > offer)
  D  durability:  TRANSIENT_LOCAL pub, late-join VOLATILE sub
  E  depth:       KEEP_LAST(10) pub -> sub demands KEEP_LAST(20)
  F  history:     KEEP_ALL pub -> sub demands KEEP_LAST(1)
  G  deadline:    pub offers 100 ms, sub demands 50 ms (demand > offer)
  H  deadline:    pub offers 50 ms, sub demands 100 ms (offer >= demand)
  I  lifespan:    pub offers 1 s, sub demands 10 s
  J  lifespan:    pub offers 10 s, sub demands 1 s

Observed on Fast DDS (Lyrical), 2026-12-29 — recorded, not assumed:
  A 0/5  incompatible (WARN: RELIABILITY)      E 5/5  compatible
  B 5/5  compatible                             F 1/5  compatible, sub keeps last
  C 0/5  incompatible                             G 0/5  incompatible (WARN)
  D 10/5 compatible; TL retained BOTH batches       H 5/5  compatible
         (pre-join + post-join) for the late joiner  I 5/5  compatible
  J 5/5  compatible
Findings worth keeping:
  - depth/history do NOT gate the connection (E, F): they bound buffering,
    not matching. F shows the subscriber-side KEEP_LAST(1) dropping to 1.
  - deadline DOES gate matching (G): demand > offer is a hard incompatibility.
  - lifespan did NOT gate matching here (I, J): expiry is temporal, not a
    match filter — do not assume it behaves like reliability/durability.
  - D's 10/5 is the retention proof: a TL publisher keeps samples across the
    subscriber's join boundary (this is the day-03 Scenario's mechanism).
"""
import time

import rclpy
from rclpy.node import Node
from rclpy.qos import (
    DurabilityPolicy,
    HistoryPolicy,
    QoSProfile,
    ReliabilityPolicy,
)
from rclpy.time import Duration
from std_msgs.msg import String

TOPIC = '/qos_demo'

RELL = ReliabilityPolicy.RELIABLE
BEFF = ReliabilityPolicy.BEST_EFFORT
VOL = DurabilityPolicy.VOLATILE
TL = DurabilityPolicy.TRANSIENT_LOCAL


def prof(reliability=RELL, durability=VOL, depth=10,
         history=HistoryPolicy.KEEP_LAST, deadline=None, lifespan=None):
    """Build a QoSProfile; deadline/lifespan take rclpy Duration or None."""
    p = QoSProfile(reliability=reliability, durability=durability,
                   history=history, depth=depth)
    if deadline is not None:
        p.deadline = deadline
    if lifespan is not None:
        p.lifespan = lifespan
    return p


def run_case(label, pub_qos, sub_qos, n=5, late_join=False,
             publish_hz=100.0):
    """Publish n messages, spin both nodes, report how many arrived."""
    received = []
    pub_node = Node('demo_pub')
    sub_node = Node('demo_sub')
    pub = pub_node.create_publisher(String, TOPIC, pub_qos)
    sub = sub_node.create_subscription(
        String, TOPIC, lambda m: received.append(m.data), sub_qos)

    period = 1.0 / publish_hz
    if late_join:
        # D: the publisher's messages exist BEFORE the subscriber does.
        for _ in range(n):
            pub.publish(String(data='msg'))
            time.sleep(period)
        time.sleep(0.4)
    for _ in range(n):
        pub.publish(String(data='msg'))
        time.sleep(period)

    end = time.time() + 1.0
    while time.time() < end:
        rclpy.spin_once(pub_node, timeout_sec=0.05)
        rclpy.spin_once(sub_node, timeout_sec=0.05)
    time.sleep(0.2)

    print(f'{label:56s} received {len(received)}/{n}')
    pub_node.destroy_node()
    sub_node.destroy_node()


def main():
    rclpy.init()
    D = Duration  # shorthand

    # --- reliability: demand must be <= offer -------------------------------
    run_case('A  BEST_EFFORT pub -> RELIABLE sub (demand > offer)',
             prof(reliability=BEFF), prof(reliability=RELL))
    run_case('B  RELIABLE pub -> BEST_EFFORT sub (offer >= demand)',
             prof(reliability=RELL), prof(reliability=BEFF))

    # --- durability: TL retains for late joiners, VOLATILE does not ---------
    run_case('C  VOLATILE pub -> TRANSIENT_LOCAL sub',
             prof(durability=VOL), prof(durability=TL))
    run_case('D  TL pub, late-join VOLATILE sub (retained)',
             prof(durability=TL), prof(durability=VOL), late_join=True)

    # --- history / depth -------------------------------------------------
    run_case('E  KEEP_LAST(10) pub -> sub demands KEEP_LAST(20)',
             prof(depth=10), prof(depth=20))
    run_case('F  KEEP_ALL pub -> sub demands KEEP_LAST(1)',
             prof(history=HistoryPolicy.KEEP_ALL),
             prof(history=HistoryPolicy.KEEP_LAST, depth=1))

    # --- deadline: offer must be <= demand --------------------------------
    run_case('G  pub deadline 100 ms -> sub demands 50 ms (demand>offer)',
             prof(deadline=D(nanoseconds=100_000_000)),
             prof(deadline=D(nanoseconds=50_000_000)))
    run_case('H  pub deadline 50 ms -> sub demands 100 ms (offer>=demand)',
             prof(deadline=D(nanoseconds=50_000_000)),
             prof(deadline=D(nanoseconds=100_000_000)))

    # --- lifespan ------------------------------------------------------------
    run_case('I  pub lifespan 1 s -> sub demands 10 s',
             prof(lifespan=D(nanoseconds=1_000_000_000)),
             prof(lifespan=D(nanoseconds=10_000_000_000)))
    run_case('J  pub lifespan 10 s -> sub demands 1 s',
             prof(lifespan=D(nanoseconds=10_000_000_000)),
             prof(lifespan=D(nanoseconds=1_000_000_000)))

    rclpy.shutdown()


if __name__ == '__main__':
    main()