// osc_unit_test.cpp — the OSC codec and the field mapping of "roc osc",
// without a network and without a ROS graph.
//
//   1. the two example messages of the OSC 1.0 specification, byte for byte
//   2. every argument type the decoder knows, bundles, and the limits
//   3. malformed input: every truncation of valid packets and random bytes
//      must be refused or decoded, never read out of bounds
//   4. values <-> message fields for the cases fields.hpp documents

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "example_interfaces/msg/w_string.hpp"
#include "geometry_msgs/msg/pose_stamped.hpp"
#include "geometry_msgs/msg/pose_with_covariance.hpp"
#include "geometry_msgs/msg/twist.hpp"
#include "rcl_interfaces/msg/parameter_value.hpp"
#include "sensor_msgs/msg/joint_state.hpp"
#include "sensor_msgs/msg/region_of_interest.hpp"
#include "std_msgs/msg/float64_multi_array.hpp"
#include "std_msgs/msg/string.hpp"
#include "std_msgs/msg/u_int8.hpp"

#include "fields.hpp"
#include "osc.hpp"
#include "typesupport.hpp"

namespace osc = roc::osc;
using roc::tool::fill_fields;
using roc::tool::load_type;
using roc::tool::read_fields;
using roc::tool::Stamp;

static int failures = 0;

#define CHECK(condition) \
  do { \
    if (!(condition)) { \
      std::fprintf(stderr, "FAILED  %s:%d  %s\n", __FILE__, __LINE__, #condition); \
      ++failures; \
    } \
  } while (0)

static std::vector<osc::Argument> numbers(std::initializer_list<double> list)
{
  std::vector<osc::Argument> out;
  for (const double value : list) {
    out.push_back(osc::Argument::real(value));
  }
  return out;
}

static bool decode_one(const std::vector<uint8_t> & bytes, osc::Message & message)
{
  std::vector<osc::Message> messages;
  if (!osc::decode_packet(bytes.data(), bytes.size(), messages) || messages.size() != 1) {
    return false;
  }
  message = messages[0];
  return true;
}

// ── 1. the specification's examples ───────────────────────────────────────

static void test_specification_examples()
{
  const std::vector<uint8_t> first = {
    0x2f, 0x6f, 0x73, 0x63, 0x69, 0x6c, 0x6c, 0x61, 0x74, 0x6f, 0x72, 0x2f, 0x34, 0x2f, 0x66, 0x72,
    0x65, 0x71, 0x75, 0x65, 0x6e, 0x63, 0x79, 0x00, 0x2c, 0x66, 0x00, 0x00, 0x43, 0xdc, 0x00, 0x00};
  osc::Message frequency("/oscillator/4/frequency");
  frequency.add(440.0f);
  CHECK(osc::encode(frequency) == first);
  osc::Message decoded;
  CHECK(decode_one(first, decoded));
  CHECK(decoded.address == "/oscillator/4/frequency");
  CHECK(decoded.args.size() == 1 && decoded.args[0].type == osc::Argument::Type::Float);
  CHECK(decoded.args.size() == 1 && decoded.args[0].f == 440.0);

  const std::vector<uint8_t> second = {
    0x2f, 0x66, 0x6f, 0x6f, 0x00, 0x00, 0x00, 0x00, 0x2c, 0x69, 0x69, 0x73, 0x66, 0x66, 0x00, 0x00,
    0x00, 0x00, 0x03, 0xe8, 0xff, 0xff, 0xff, 0xff, 0x68, 0x65, 0x6c, 0x6c, 0x6f, 0x00, 0x00, 0x00,
    0x3f, 0x9d, 0xf3, 0xb6, 0x40, 0xb5, 0xb2, 0x2d};
  osc::Message foo("/foo");
  foo.add(1000).add(-1).add("hello").add(1.234f).add(5.678f);
  CHECK(osc::encode(foo) == second);
  CHECK(decode_one(second, decoded));
  CHECK(decoded.args.size() == 5);
  if (decoded.args.size() == 5) {
    CHECK(decoded.args[0].i == 1000 && decoded.args[1].i == -1);
    CHECK(decoded.args[2].s == "hello");
    CHECK(std::fabs(decoded.args[3].f - 1.234) < 1e-6 && std::fabs(decoded.args[4].f - 5.678) < 1e-6);
  }
}

// ── 2. argument types, bundles, limits ────────────────────────────────────

static void put_u32(std::vector<uint8_t> & out, uint32_t value)
{
  out.push_back(static_cast<uint8_t>(value >> 24));
  out.push_back(static_cast<uint8_t>(value >> 16));
  out.push_back(static_cast<uint8_t>(value >> 8));
  out.push_back(static_cast<uint8_t>(value));
}

static void put_text(std::vector<uint8_t> & out, const std::string & text)
{
  out.insert(out.end(), text.begin(), text.end());
  out.push_back(0);
  while (out.size() % 4 != 0) {
    out.push_back(0);
  }
}

static std::vector<uint8_t> bundle_of(const std::vector<std::vector<uint8_t>> & elements)
{
  std::vector<uint8_t> out;
  put_text(out, "#bundle");
  put_u32(out, 0);
  put_u32(out, 1);        // time tag "immediately"
  for (const auto & element : elements) {
    put_u32(out, static_cast<uint32_t>(element.size()));
    out.insert(out.end(), element.begin(), element.end());
  }
  return out;
}

static void test_types_and_bundles()
{
  // Whole numbers beyond 32 bits and 64 bit floats keep their value.
  osc::Message wide("/wide");
  wide.add(static_cast<int64_t>(5000000000LL));
  wide.args.push_back(osc::Argument::real(0.1, true));
  osc::Message decoded;
  CHECK(decode_one(osc::encode(wide), decoded));
  CHECK(decoded.args.size() == 2 && decoded.args[0].i == 5000000000LL);
  CHECK(decoded.args.size() == 2 && decoded.args[1].f == 0.1 && decoded.args[1].wide);

  // A text ends at its first zero byte.
  osc::Message cut("/cut");
  cut.add(std::string("ab\0cd", 5));
  CHECK(decode_one(osc::encode(cut), decoded));
  CHECK(decoded.args.size() == 1 && decoded.args[0].s == "ab");

  // T F N I [ ] carry no data; b and t are skipped; c r m are numbers.
  std::vector<uint8_t> mixed;
  put_text(mixed, "/mixed");
  put_text(mixed, ",TFNI[i]btcs");
  put_u32(mixed, 7);                                  // i
  put_u32(mixed, 5);                                  // b: five bytes, padded to eight
  mixed.insert(mixed.end(), {1, 2, 3, 4, 5, 0, 0, 0});
  put_u32(mixed, 0); put_u32(mixed, 1);               // t
  put_u32(mixed, 'x');                                // c
  put_text(mixed, "end");                             // s
  CHECK(decode_one(mixed, decoded));
  CHECK(decoded.args.size() == 5);
  if (decoded.args.size() == 5) {
    CHECK(decoded.args[0].i == 1 && decoded.args[1].i == 0 && decoded.args[2].i == 7);
    CHECK(decoded.args[3].i == 'x' && decoded.args[4].s == "end");
  }

  // An unknown type makes the packet invalid, a wrong start too.
  std::vector<uint8_t> unknown;
  put_text(unknown, "/x");
  put_text(unknown, ",q");
  CHECK(!decode_one(unknown, decoded));
  std::vector<uint8_t> no_slash;
  put_text(no_slash, "x");
  CHECK(!decode_one(no_slash, decoded));
  CHECK(!decode_one({}, decoded));

  // An address alone is a message without arguments.
  std::vector<uint8_t> bare;
  put_text(bare, "/bare");
  CHECK(decode_one(bare, decoded) && decoded.args.empty());

  // Bundles, also nested, are unpacked in order.
  osc::Message a("/a"); a.add(1);
  osc::Message b("/b"); b.add("two");
  osc::Message c("/c"); c.add(3.0f);
  const auto nested = bundle_of({osc::encode(b), osc::encode(c)});
  const auto outer = bundle_of({osc::encode(a), nested});
  std::vector<osc::Message> messages;
  CHECK(osc::decode_packet(outer.data(), outer.size(), messages));
  CHECK(messages.size() == 3);
  if (messages.size() == 3) {
    CHECK(messages[0].address == "/a" && messages[1].address == "/b" && messages[2].address == "/c");
  }

  // Too deep, an element that runs past the end, an element of odd size.
  std::vector<uint8_t> deep = osc::encode(a);
  for (int level = 0; level < osc::kMaxBundleDepth; ++level) {
    deep = bundle_of({deep});
  }
  messages.clear();
  CHECK(osc::decode_packet(deep.data(), deep.size(), messages));
  deep = bundle_of({deep});
  messages.clear();
  CHECK(!osc::decode_packet(deep.data(), deep.size(), messages));

  std::vector<uint8_t> overrun = bundle_of({osc::encode(a)});
  overrun[16 + 3] = 0x40;       // the element claims 64 bytes
  messages.clear();
  CHECK(!osc::decode_packet(overrun.data(), overrun.size(), messages));
  std::vector<uint8_t> odd = bundle_of({osc::encode(a)});
  odd[16 + 3] = 0x0a;
  messages.clear();
  CHECK(!osc::decode_packet(odd.data(), odd.size(), messages));

  // More arguments than allowed.
  std::vector<uint8_t> many;
  put_text(many, "/many");
  put_text(many, "," + std::string(osc::kMaxArguments + 1, 'T'));
  CHECK(!decode_one(many, decoded));
  many.clear();
  put_text(many, "/many");
  put_text(many, "," + std::string(osc::kMaxArguments, 'T'));
  CHECK(decode_one(many, decoded) && decoded.args.size() == osc::kMaxArguments);
}

// ── 3. malformed input ────────────────────────────────────────────────────

static void test_malformed()
{
  // Every truncation of valid packets.  The copy has exactly the truncated
  // size, so a read past the end is a read past the allocation.
  osc::Message message("/some/address");
  message.add(1).add(2.5f).add("a text of some length").add(static_cast<int64_t>(1) << 40);
  message.args.push_back(osc::Argument::real(1.5, true));
  std::vector<std::vector<uint8_t>> packets;
  packets.push_back(osc::encode(message));
  packets.push_back(bundle_of({osc::encode(message), osc::encode(message)}));
  for (const auto & packet : packets) {
    for (size_t length = 0; length < packet.size(); ++length) {
      const std::vector<uint8_t> truncated(packet.begin(), packet.begin() + static_cast<long>(length));
      std::vector<osc::Message> messages;
      osc::decode_packet(truncated.data(), truncated.size(), messages);
    }
  }

  // Random bytes, and valid packets with random bytes changed.
  uint32_t state = 12345;
  const auto next = [&state] {
      state = state * 1664525u + 1013904223u;
      return state >> 8;
    };
  size_t accepted = 0;
  for (int round = 0; round < 200000; ++round) {
    std::vector<uint8_t> bytes;
    if (round % 2 == 0) {
      bytes.resize(next() % 96);
      for (auto & byte : bytes) {
        byte = static_cast<uint8_t>(next());
      }
      if (!bytes.empty() && round % 4 == 0) {
        bytes[0] = '/';
      }
    } else {
      bytes = packets[static_cast<size_t>(round / 2) % packets.size()];
      const size_t changes = 1 + next() % 4;
      for (size_t n = 0; n < changes; ++n) {
        bytes[next() % bytes.size()] = static_cast<uint8_t>(next());
      }
    }
    std::vector<osc::Message> messages;
    if (osc::decode_packet(bytes.data(), bytes.size(), messages)) {
      ++accepted;
      // What was accepted can be encoded again.
      for (const auto & decoded : messages) {
        CHECK(!osc::encode(decoded).empty());
      }
    }
  }
  CHECK(accepted > 0);
}

// ── 4. values <-> fields ──────────────────────────────────────────────────

static void test_fields()
{
  const Stamp stamp{1234, 5678};

  // Nested messages, in declaration order.
  {
    const auto type = load_type("geometry_msgs/msg/Twist");
    geometry_msgs::msg::Twist twist;
    CHECK(fill_fields(type->members, &twist, numbers({1, 2, 3, 4, 5, 6.5}), stamp).empty());
    CHECK(twist.linear.x == 1 && twist.linear.z == 3 && twist.angular.x == 4 && twist.angular.z == 6.5);
    std::vector<osc::Argument> values;
    CHECK(read_fields(type->members, &twist, values, 100, false));
    CHECK(values.size() == 6 && values[5].f == 6.5);

    // Fewer values: the rest keeps its default.  More: refused.
    geometry_msgs::msg::Twist partial;
    CHECK(fill_fields(type->members, &partial, numbers({9, 8}), stamp).empty());
    CHECK(partial.linear.x == 9 && partial.linear.y == 8 && partial.angular.z == 0);
    geometry_msgs::msg::Twist excess;
    const std::string reason =
      fill_fields(type->members, &excess, numbers({1, 2, 3, 4, 5, 6, 7}), stamp);
    CHECK(reason == "7 values given, the type takes 6");
  }

  // A header takes no values and gets the stamp.
  {
    const auto type = load_type("geometry_msgs/msg/PoseStamped");
    geometry_msgs::msg::PoseStamped pose;
    CHECK(fill_fields(type->members, &pose, numbers({1, 2, 3, 0, 0, 0, 1}), stamp).empty());
    CHECK(pose.header.stamp.sec == 1234 && pose.header.stamp.nanosec == 5678);
    CHECK(pose.header.frame_id.empty());
    CHECK(pose.pose.position.z == 3 && pose.pose.orientation.w == 1);
    std::vector<osc::Argument> values;
    CHECK(read_fields(type->members, &pose, values, 100, false));
    CHECK(values.size() == 7);
  }

  // Whole-number fields: nearest, limited to the range.  bool: not zero.
  {
    const auto type = load_type("sensor_msgs/msg/RegionOfInterest");
    sensor_msgs::msg::RegionOfInterest region;
    CHECK(fill_fields(type->members, &region, numbers({300, -4, 1.4, 1.6, 0.5}), stamp).empty());
    CHECK(region.x_offset == 300 && region.y_offset == 0 && region.height == 1 && region.width == 2);
    CHECK(region.do_rectify == true);
    std::vector<osc::Argument> values;
    CHECK(read_fields(type->members, &region, values, 100, false));
    CHECK(values.size() == 5 && values[0].type == osc::Argument::Type::Int && values[0].i == 300);
    CHECK(values.size() == 5 && values[4].i == 1);

    const auto byte_type = load_type("std_msgs/msg/UInt8");
    std_msgs::msg::UInt8 byte;
    CHECK(fill_fields(byte_type->members, &byte, numbers({300}), stamp).empty());
    CHECK(byte.data == 255);

    sensor_msgs::msg::RegionOfInterest bad;
    CHECK(!fill_fields(type->members, &bad, numbers({std::nan("")}), stamp).empty());
    CHECK(!fill_fields(type->members, &bad, {osc::Argument::text("three")}, stamp).empty());
  }

  // A number is not a text.
  {
    const auto type = load_type("std_msgs/msg/String");
    std_msgs::msg::String text;
    CHECK(fill_fields(type->members, &text, {osc::Argument::text("hello")}, stamp).empty());
    CHECK(text.data == "hello");
    CHECK(!fill_fields(type->members, &text, numbers({1}), stamp).empty());
  }

  // MultiArray: the layout takes no values, the data takes them all.
  {
    const auto type = load_type("std_msgs/msg/Float64MultiArray");
    std_msgs::msg::Float64MultiArray array;
    CHECK(fill_fields(type->members, &array, numbers({1, 2.5, 3}), stamp).empty());
    CHECK(array.data.size() == 3 && array.data[1] == 2.5 && array.layout.dim.empty());
    std_msgs::msg::Float64MultiArray empty;
    CHECK(fill_fields(type->members, &empty, {}, stamp).empty() && empty.data.empty());
    std::vector<osc::Argument> values;
    CHECK(read_fields(type->members, &array, values, 100, true));
    CHECK(values.size() == 3 && values[1].f == 2.5 && values[1].wide);

    // Reading stops at the limit.
    std_msgs::msg::Float64MultiArray large;
    large.data.assign(50, 1.0);
    values.clear();
    CHECK(!read_fields(type->members, &large, values, 49, false));
    values.clear();
    CHECK(read_fields(type->members, &large, values, 50, false));
  }

  // A fixed array takes as many values as it has places.
  {
    const auto type = load_type("geometry_msgs/msg/PoseWithCovariance");
    geometry_msgs::msg::PoseWithCovariance pose;
    CHECK(fill_fields(type->members, &pose, numbers({0, 0, 0, 0, 0, 0, 1, 11, 22}), stamp).empty());
    CHECK(pose.covariance[0] == 11 && pose.covariance[1] == 22 && pose.covariance[2] == 0);
    std::vector<osc::Argument> full(43, osc::Argument::real(1.0));
    CHECK(fill_fields(type->members, &pose, full, stamp).empty());
    full.push_back(osc::Argument::real(1.0));
    CHECK(!fill_fields(type->members, &pose, full, stamp).empty());
  }

  // wstring fields: UTF-8 on the OSC side.
  {
    const auto type = load_type("example_interfaces/msg/WString");
    example_interfaces::msg::WString text;
    const std::string original = "h\xc3\xa9llo \xe2\x82\xac \xf0\x9d\x84\x9e";   // é, €, 𝄞
    CHECK(fill_fields(type->members, &text, {osc::Argument::text(original)}, stamp).empty());
    CHECK(text.data.size() == 10);      // 𝄞 is a surrogate pair
    std::vector<osc::Argument> values;
    CHECK(read_fields(type->members, &text, values, 10, false));
    CHECK(values.size() == 1 && values[0].s == original);
  }

  // Reading sequences of every kind, std::vector<bool> included.
  {
    const auto type = load_type("rcl_interfaces/msg/ParameterValue");
    rcl_interfaces::msg::ParameterValue value;
    value.type = 9;
    value.integer_value = -5000000000LL;
    value.bool_array_value = {true, false, true};
    value.string_array_value = {"a", "b"};
    std::vector<osc::Argument> values;
    CHECK(read_fields(type->members, &value, values, 100, false));
    // type, bool, integer, double, string, (no bytes), 3 bools, (no ints), (no doubles), 2 strings
    CHECK(values.size() == 10);
    if (values.size() == 10) {
      CHECK(values[0].i == 9 && values[2].i == -5000000000LL && values[4].s.empty());
      CHECK(values[5].i == 1 && values[6].i == 0 && values[7].i == 1);
      CHECK(values[8].s == "a" && values[9].s == "b");
    }
  }

  // A sequence that is not the last field takes everything: JointState
  // cannot be filled from numbers, and says why.
  {
    const auto type = load_type("sensor_msgs/msg/JointState");
    sensor_msgs::msg::JointState state;
    const std::string reason = fill_fields(type->members, &state, numbers({0.1, 0.2}), stamp);
    CHECK(reason.find("name") != std::string::npos);
  }

  // Types this ROC does not have.
  bool thrown = false;
  try {
    load_type("no_such_package/msg/Nothing");
  } catch (const std::exception &) {
    thrown = true;
  }
  CHECK(thrown);
  thrown = false;
  try {
    load_type("std_msgs/msg/NoSuchMessage");
  } catch (const std::exception &) {
    thrown = true;
  }
  CHECK(thrown);
  thrown = false;
  try {
    load_type("nonsense");
  } catch (const std::exception &) {
    thrown = true;
  }
  CHECK(thrown);
}

int main()
{
  test_specification_examples();
  test_types_and_bundles();
  test_malformed();
  test_fields();
  if (failures != 0) {
    std::fprintf(stderr, "osc_unit_test: %d check(s) failed\n", failures);
    return 1;
  }
  std::fprintf(stderr, "osc_unit_test: ok\n");
  return 0;
}
