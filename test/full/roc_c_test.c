// roc_c_test.c
//
// The C side of the stack on the DDS wire: rcl + rclc executor +
// rosidl_typesupport_c.  Publishes std_msgs/Int32 values 1..5 and expects
// to take the same five back through a subscription.

#include <stdio.h>

#include "rcl/rcl.h"
#include "rclc/executor.h"
#include "rclc/rclc.h"
#include "std_msgs/msg/int32.h"

#define COUNT 5

static int received = 0;
static int sum = 0;

static void on_message(const void * message)
{
  const std_msgs__msg__Int32 * value = (const std_msgs__msg__Int32 *)message;
  ++received;
  sum += value->data;
}

#define CHECK(call) \
  do { \
    rcl_ret_t ret_ = (call); \
    if (ret_ != RCL_RET_OK) { \
      fprintf(stderr, "FAIL: %s returned %d: %s\n", #call, (int)ret_, \
        rcl_get_error_string().str); \
      return 1; \
    } \
  } while (0)

int main(int argc, const char * const * argv)
{
  rcl_allocator_t allocator = rcl_get_default_allocator();
  rclc_support_t support;
  CHECK(rclc_support_init(&support, argc, argv, &allocator));

  rcl_node_t node = rcl_get_zero_initialized_node();
  CHECK(rclc_node_init_default(&node, "roc_c_test", "", &support));

  const rosidl_message_type_support_t * type_support =
    ROSIDL_GET_MSG_TYPE_SUPPORT(std_msgs, msg, Int32);
  rcl_publisher_t publisher = rcl_get_zero_initialized_publisher();
  CHECK(rclc_publisher_init_default(
      &publisher, &node, type_support, "roc_test/c_counter"));
  rcl_subscription_t subscription = rcl_get_zero_initialized_subscription();
  CHECK(rclc_subscription_init_default(
      &subscription, &node, type_support, "roc_test/c_counter"));

  rclc_executor_t executor = rclc_executor_get_zero_initialized_executor();
  CHECK(rclc_executor_init(&executor, &support.context, 1, &allocator));
  std_msgs__msg__Int32 incoming;
  std_msgs__msg__Int32__init(&incoming);
  CHECK(rclc_executor_add_subscription(
      &executor, &subscription, &incoming, &on_message, ON_NEW_DATA));

  // Wait until DDS has matched the publisher with the subscription.
  size_t matched = 0;
  for (int i = 0; i < 300 && matched == 0; ++i) {
    rclc_executor_spin_some(&executor, RCL_MS_TO_NS(50));
    CHECK(rcl_publisher_get_subscription_count(&publisher, &matched));
  }
  if (matched == 0) {
    fprintf(stderr, "FAIL: publisher and subscription never matched\n");
    return 1;
  }

  for (int i = 1; i <= COUNT; ++i) {
    std_msgs__msg__Int32 outgoing;
    std_msgs__msg__Int32__init(&outgoing);
    outgoing.data = i;
    CHECK(rcl_publish(&publisher, &outgoing, NULL));
  }
  for (int i = 0; i < 300 && received < COUNT; ++i) {
    rclc_executor_spin_some(&executor, RCL_MS_TO_NS(50));
  }

  CHECK(rclc_executor_fini(&executor));
  CHECK(rcl_subscription_fini(&subscription, &node));
  CHECK(rcl_publisher_fini(&publisher, &node));
  CHECK(rcl_node_fini(&node));
  CHECK(rclc_support_fini(&support));

  if (received != COUNT || sum != COUNT * (COUNT + 1) / 2) {
    fprintf(stderr, "FAIL: received %d of %d, sum %d\n", received, COUNT, sum);
    return 1;
  }
  fprintf(stderr, "roc_c_test: ok\n");
  return 0;
}
