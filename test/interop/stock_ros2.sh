#!/bin/bash
# Checks a ROC build against a stock ROS 2 Jazzy install on the same machine.
#
#   test/interop/stock_ros2.sh [--topics-only] <stock rmw>
#
#   <stock rmw>     rmw_cyclonedds_cpp or rmw_fastrtps_cpp: the middleware the
#                   stock side uses.  ROC always uses Cyclone DDS.
#   --topics-only   stop after the graph and topic checks.  Services, actions
#                   and parameters do not work between Cyclone DDS and
#                   Fast DDS, in stock ROS 2 either.
#
# Environment:
#   ROC_BIN         directory with roc_full_test        (default: build/bin)
#   STOCK_SETUP     setup script of the stock install   (default:
#                   /opt/ros/jazzy/setup.bash)
#   STOCK_PREFIX    command prefix that enters the stock environment, used
#                   instead of STOCK_SETUP, for example
#                   "micromamba run -n ros"
#
# The ROC programs run with a clean environment, so they use the discovery
# range ROC was built with (LOCALHOST unless configured otherwise).  The
# stock side is given ROS_AUTOMATIC_DISCOVERY_RANGE=LOCALHOST.  Nothing
# leaves the machine.
#
# Do not source the stock setup script in the shell that runs this: the
# ROC programs would then load the stock libraries.

TOPICS_ONLY=
if [ "$1" = "--topics-only" ]; then TOPICS_ONLY=1; shift; fi
STOCK_RMW=${1:-rmw_cyclonedds_cpp}
ROC_BIN=${ROC_BIN:-build/bin}
STOCK_SETUP=${STOCK_SETUP:-/opt/ros/jazzy/setup.bash}
if [ ! -x "$ROC_BIN/roc_full_test" ]; then
  echo "no roc_full_test in $ROC_BIN (set ROC_BIN)" >&2; exit 2
fi
unset ROS_AUTOMATIC_DISCOVERY_RANGE ROS_LOCALHOST_ONLY ROS_STATIC_PEERS CYCLONEDDS_URI

LOG=$(mktemp -d)
trap 'rm -rf "$LOG"' EXIT

pass=0; fail=0
ok()   { echo "  PASS  $1"; pass=$((pass+1)); }
bad()  { echo "  FAIL  $1"; [ -n "$2" ] && echo "$2" | tail -4 | sed 's/^/        | /' | cut -c1-200; fail=$((fail+1)); }
expect() { if echo "$2" | grep -q -- "$3"; then ok "$1"; else bad "$1" "$2"; fi; }
stock() {
  local env="RMW_IMPLEMENTATION=$STOCK_RMW ROS_DOMAIN_ID=$ROS_DOMAIN_ID ROS_AUTOMATIC_DISCOVERY_RANGE=LOCALHOST"
  if [ -n "$STOCK_PREFIX" ]; then
    timeout "${T:-40}" $STOCK_PREFIX env $env "$@" 2>&1
  else
    timeout "${T:-40}" env $env bash -c 'source "$0" && exec "$@"' "$STOCK_SETUP" "$@" 2>&1
  fi
}
echo "== stock side: $STOCK_RMW =="

export ROS_DOMAIN_ID=91
"$ROC_BIN"/roc_full_test talker 2>$LOG/roc_talker.log & tp=$!
sleep 1
out=$(stock ros2 node list --no-daemon --spin-time 4);            expect "graph: stock 'ros2 node list' sees /roc_talker" "$out" "/roc_talker"
out=$(stock ros2 topic list -t --no-daemon --spin-time 4);        expect "graph: stock sees /roc_test/chatter [std_msgs/msg/String]" "$out" "/roc_test/chatter \[std_msgs/msg/String\]"
out=$(stock ros2 topic echo --once --full-length /roc_test/chatter std_msgs/msg/String); expect "topic: stock 'ros2 topic echo' reads ROC's 8 kB string" "$out" "roc message [0-9]* aaaa*\|roc message [0-9]* [a-z]\{100\}"
wait $tp; [ $? -eq 0 ] && ok "topic: ROC talker exits clean" || bad "topic: ROC talker exit" "$(cat $LOG/roc_talker.log)"

export ROS_DOMAIN_ID=92
"$ROC_BIN"/roc_full_test hear /chatter 3 2>$LOG/roc_hear.log & hp=$!
T=12 stock ros2 run demo_nodes_cpp talker >/dev/null
wait $hp; rc=$?; out=$(cat $LOG/roc_hear.log)
[ $rc -eq 0 ] && expect "topic: ROC hears stock demo_nodes_cpp talker" "$out" "heard: Hello World" || bad "topic: ROC hears stock talker" "$out"

if [ -z "$TOPICS_ONLY" ]; then

export ROS_DOMAIN_ID=93
"$ROC_BIN"/roc_full_test add_server 2>$LOG/roc_add_server.log & sp=$!
for i in 1 2 3; do out=$(stock ros2 service call /roc_test/add_two_ints example_interfaces/srv/AddTwoInts "{a: 40, b: 2}"); done
expect "service: stock 'ros2 service call' gets sum=42 from ROC server" "$out" "sum=42"
wait $sp; [ $? -eq 0 ] && ok "service: ROC server served 3 stock requests" || bad "service: ROC server exit" "$(cat $LOG/roc_add_server.log)"

export ROS_DOMAIN_ID=94
T=30 stock ros2 run demo_nodes_cpp add_two_ints_server >/dev/null & ssp=$!
sleep 3
out=$("$ROC_BIN"/roc_full_test add_client --ros-args -r /roc_test/add_two_ints:=/add_two_ints 2>&1); rc=$?
[ $rc -eq 0 ] && ok "service: ROC client calls stock demo add_two_ints_server" || bad "service: ROC client -> stock server" "$out"
pkill -f add_two_ints_server; wait $ssp 2>/dev/null

export ROS_DOMAIN_ID=95
"$ROC_BIN"/roc_full_test param_server 2>$LOG/roc_param.log & pp=$!
sleep 1
out=$(stock ros2 param get /roc_param_server speed);        expect "param: stock 'ros2 param get' reads 1.5 from ROC node" "$out" "1.5"
out=$(stock ros2 param set /roc_param_server speed 2.5);    expect "param: stock 'ros2 param set' succeeds on ROC node" "$out" "successful"
out=$(stock ros2 param list /roc_param_server);             expect "param: stock 'ros2 param list' shows ROC parameters" "$out" "label"
stock ros2 param set /roc_param_server done true >/dev/null
wait $pp; [ $? -eq 0 ] && ok "param: ROC node saw the values set by stock" || bad "param: ROC param_server exit" "$(cat $LOG/roc_param.log)"

export ROS_DOMAIN_ID=96
"$ROC_BIN"/roc_full_test fib_server 2>$LOG/roc_fib.log & fp=$!
sleep 1
out=$(stock ros2 action send_goal /roc_test/fibonacci example_interfaces/action/Fibonacci "{order: 8}")
if echo "$out" | grep -q "SUCCEEDED" && echo "$out" | grep -q "21"; then ok "action: stock 'ros2 action send_goal' gets the Fibonacci result from ROC"; else bad "action: stock goal -> ROC server" "$out"; fi
wait $fp; [ $? -eq 0 ] && ok "action: ROC action server exits clean" || bad "action: ROC fib_server exit" "$(cat $LOG/roc_fib.log)"

export ROS_DOMAIN_ID=97
"$ROC_BIN"/roc_full_test lifecycle_node 2>$LOG/roc_lc.log & lp=$!
sleep 1
out=$(stock ros2 lifecycle set /roc_lifecycle configure);   expect "lifecycle: stock 'ros2 lifecycle set configure' on ROC node" "$out" "successful"
out=$(stock ros2 lifecycle set /roc_lifecycle activate);    expect "lifecycle: stock 'ros2 lifecycle set activate' on ROC node" "$out" "successful"
out=$(stock ros2 lifecycle get /roc_lifecycle);             expect "lifecycle: stock 'ros2 lifecycle get' reports active" "$out" "active"
wait $lp 2>/dev/null

fi  # TOPICS_ONLY

echo "== $STOCK_RMW: $pass passed, $fail failed =="
[ $fail -eq 0 ]
