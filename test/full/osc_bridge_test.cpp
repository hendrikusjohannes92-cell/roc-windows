// osc_bridge_test.cpp — "roc osc" from the outside.
//
// This program is everything around the bridge at once: an application that
// speaks OSC, a second OSC program with a fixed port (the role AbletonOSC
// has in Ableton Live), and a ROS node.  The bridge runs as a separate
// process, started by the test next to this one:
//
//   roc osc --port <P> --allow-quit --lease 1
//           --peer /fake=127.0.0.1:<A>,<B>
//           --type /osc_test/declared=geometry_msgs/msg/Vector3
//   osc_bridge_test <P> <A> <B>
//
// Every step sends on one side and waits for the result on the other.

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include "geometry_msgs/msg/point.hpp"
#include "geometry_msgs/msg/pose_stamped.hpp"
#include "geometry_msgs/msg/twist.hpp"
#include "geometry_msgs/msg/vector3.hpp"
#include "rclcpp/rclcpp.hpp"
#include "roc_interfaces/msg/osc.hpp"
#include "std_msgs/msg/float64_multi_array.hpp"
#include "std_msgs/msg/string.hpp"

#include "osc.hpp"

using namespace std::chrono_literals;
namespace osc = roc::osc;
using Clock = std::chrono::steady_clock;

namespace
{

int failures = 0;

void check(bool condition, const char * what)
{
  std::fprintf(stderr, "[osc_bridge_test] %-58s %s\n", what, condition ? "ok" : "FAILED");
  if (!condition) {
    ++failures;
  }
}

// What the ROS side has received, written by the executor thread.
template<typename T>
class Latest
{
public:
  void set(const T & value)
  {
    std::lock_guard<std::mutex> lock(mutex_);
    value_ = value;
    ++count_;
  }
  std::optional<T> get()
  {
    std::lock_guard<std::mutex> lock(mutex_);
    return value_;
  }
  size_t count()
  {
    std::lock_guard<std::mutex> lock(mutex_);
    return count_;
  }

private:
  std::mutex mutex_;
  std::optional<T> value_;
  size_t count_ = 0;
};

// Repeats `again` ten times a second until `done` holds.
bool eventually(const std::function<bool()> & done, const std::function<void()> & again, int seconds = 20)
{
  const auto deadline = Clock::now() + std::chrono::seconds(seconds);
  while (Clock::now() < deadline) {
    if (again) {
      again();
    }
    for (int n = 0; n < 10; ++n) {
      if (done()) {
        return true;
      }
      std::this_thread::sleep_for(10ms);
    }
  }
  return done();
}

// Waits for an OSC message with this address; others are dropped.
bool wait_osc(osc::UdpSocket & socket, const std::string & address, int timeout_ms, osc::Message & out)
{
  const auto deadline = Clock::now() + std::chrono::milliseconds(timeout_ms);
  std::vector<osc::Message> messages;
  while (Clock::now() < deadline) {
    if (socket.receive(messages, 20) > 0) {
      for (const auto & message : messages) {
        if (message.address == address) {
          out = message;
          return true;
        }
      }
    }
  }
  return false;
}

void drain(osc::UdpSocket & socket)
{
  std::vector<osc::Message> messages;
  while (socket.receive(messages, 0) != 0) {
  }
}

// Not "near": that is a macro in the Windows headers.
bool about(double a, double b) {return std::fabs(a - b) < 1e-6;}

}  // namespace

int main(int argc, char ** argv)
{
  rclcpp::init(argc, argv);
  if (argc < 4) {
    std::fprintf(stderr, "usage: osc_bridge_test <bridge port> <peer port> <peer reply port>\n");
    return 2;
  }
  const uint16_t bridge_port = static_cast<uint16_t>(std::atoi(argv[1]));
  const uint16_t peer_port = static_cast<uint16_t>(std::atoi(argv[2]));
  const uint16_t peer_reply_port = static_cast<uint16_t>(std::atoi(argv[3]));

  sockaddr_in bridge;
  sockaddr_in bridge_peer_side;
  osc::make_address("127.0.0.1", bridge_port, bridge);
  osc::make_address("127.0.0.1", peer_reply_port, bridge_peer_side);

  osc::UdpSocket app;       // the application
  osc::UdpSocket app2;      // a second port of the application
  osc::UdpSocket fake;      // the program with the fixed port
  if (!app.open(0) || !app2.open(0) || !fake.open(peer_port)) {
    std::fprintf(stderr, "[osc_bridge_test] cannot open the UDP sockets\n");
    return 1;
  }

  auto node = std::make_shared<rclcpp::Node>("osc_bridge_test");

  Latest<std_msgs::msg::Float64MultiArray> numbers;
  Latest<std_msgs::msg::String> text;
  Latest<std_msgs::msg::String> once;
  Latest<roc_interfaces::msg::Osc> mixed;
  Latest<geometry_msgs::msg::Twist> twist;
  Latest<geometry_msgs::msg::PoseStamped> pose;
  Latest<geometry_msgs::msg::Point> point;
  Latest<geometry_msgs::msg::Vector3> declared;
  Latest<std_msgs::msg::Float64MultiArray> tempo;
  Latest<roc_interfaces::msg::Osc> track_name;

  auto sub_numbers = node->create_subscription<std_msgs::msg::Float64MultiArray>(
    "/osc_test/numbers", 10, [&](const std_msgs::msg::Float64MultiArray & m) {numbers.set(m);});
  auto sub_text = node->create_subscription<std_msgs::msg::String>(
    "/osc_test/text", 10, [&](const std_msgs::msg::String & m) {text.set(m);});
  auto sub_once = node->create_subscription<std_msgs::msg::String>(
    "/osc_test/once", 10, [&](const std_msgs::msg::String & m) {once.set(m);});
  auto sub_mixed = node->create_subscription<roc_interfaces::msg::Osc>(
    "/osc_test/mixed", 10, [&](const roc_interfaces::msg::Osc & m) {mixed.set(m);});
  auto sub_twist = node->create_subscription<geometry_msgs::msg::Twist>(
    "/osc_test/twist", 10, [&](const geometry_msgs::msg::Twist & m) {twist.set(m);});
  auto sub_pose = node->create_subscription<geometry_msgs::msg::PoseStamped>(
    "/osc_test/pose", 10, [&](const geometry_msgs::msg::PoseStamped & m) {pose.set(m);});
  auto sub_point = node->create_subscription<geometry_msgs::msg::Point>(
    "/osc_test/point", 10, [&](const geometry_msgs::msg::Point & m) {point.set(m);});
  auto sub_declared = node->create_subscription<geometry_msgs::msg::Vector3>(
    "/osc_test/declared", 10, [&](const geometry_msgs::msg::Vector3 & m) {declared.set(m);});
  auto sub_tempo = node->create_subscription<std_msgs::msg::Float64MultiArray>(
    "/fake/song/get/tempo", 10, [&](const std_msgs::msg::Float64MultiArray & m) {tempo.set(m);});
  auto sub_track_name = node->create_subscription<roc_interfaces::msg::Osc>(
    "/fake/track/get/name", 10, [&](const roc_interfaces::msg::Osc & m) {track_name.set(m);});

  auto pub_out = node->create_publisher<geometry_msgs::msg::Twist>("/osc_test/out", 10);
  auto pub_out_mixed = node->create_publisher<roc_interfaces::msg::Osc>("/osc_test/out_mixed", 10);
  auto pub_set_tempo =
    node->create_publisher<std_msgs::msg::Float64MultiArray>("/fake/song/set/tempo", 10);
  auto pub_get_tempo =
    node->create_publisher<std_msgs::msg::Float64MultiArray>("/fake/song/get/tempo", 10);

  rclcpp::executors::SingleThreadedExecutor executor;
  executor.add_node(node);
  std::thread spinner([&executor] {executor.spin();});

  osc::Message reply;

  // ── the bridge is there ─────────────────────────────────────────────────
  bool alive = false;
  for (int attempt = 0; attempt < 300 && !alive; ++attempt) {
    app.send(bridge, osc::Message("/roc/ping"));
    alive = wait_osc(app, "/roc/pong", 100, reply);
  }
  check(alive, "the bridge answers /roc/ping");
  check(
    alive && reply.args.size() == 2 && !reply.args[0].s.empty() &&
    reply.args[1].i == static_cast<int64_t>(node->get_node_base_interface()->get_context()->get_domain_id()),
    "the answer carries the version and the domain");

  // ── packets that are not OSC do not hurt it ─────────────────────────────
  {
    const std::vector<std::vector<uint8_t>> garbage = {
      {0x00},
      {'n', 'o', 't', ' ', 'o', 's', 'c'},
      {'/', 'x', 0, 0, ',', 'i', 0, 0},                       // an int is announced, none follows
      {'/', 'x', 0, 0, ',', 's', 0, 0, 'a', 'b', 'c', 'd'},   // a text without an end
      {'#', 'b', 'u', 'n', 'd', 'l', 'e', 0, 0, 0, 0, 0, 0, 0, 0, 1, 0xff, 0xff, 0xff, 0xff},
      std::vector<uint8_t>(4000, 0xff),
    };
    for (const auto & packet : garbage) {
      app.send(bridge, packet);
    }
    app.send(bridge, osc::Message("/roc/nonsense"));
    check(wait_osc(app, "/roc/error", 3000, reply), "an unknown command is answered with /roc/error");
    app.send(bridge, osc::Message("/roc/ping"));
    check(wait_osc(app, "/roc/pong", 3000, reply), "after malformed packets the bridge still answers");
  }

  // ── OSC -> ROS ──────────────────────────────────────────────────────────
  check(
    eventually(
      [&] {
        const auto m = numbers.get();
        return m && m->data.size() == 3 && m->data[0] == 1 && m->data[1] == 2.5 && m->data[2] == 3;
      },
      [&] {
        osc::Message m("/osc_test/numbers");
        m.add(1).add(2.5f).add(3);
        app.send(bridge, m);
      }),
    "numbers arrive as std_msgs/Float64MultiArray");

  check(
    eventually(
      [&] {const auto m = text.get(); return m && m->data == "hello";},
      [&] {
        osc::Message m("/osc_test/text");
        m.add("hello");
        app.send(bridge, m);
      }),
    "one text arrives as std_msgs/String");

  check(
    eventually(
      [&] {
        const auto m = mixed.get();
        return m && m->types == "isf" && m->numbers.size() == 2 && m->numbers[0] == 7 &&
               m->numbers[1] == 0.5 && m->strings.size() == 1 && m->strings[0] == "seven";
      },
      [&] {
        osc::Message m("/osc_test/mixed");
        m.add(7).add("seven").add(0.5f);
        app.send(bridge, m);
      }),
    "numbers and texts together arrive as roc_interfaces/Osc");

  check(
    eventually(
      [&] {
        const auto m = twist.get();
        return m && m->linear.x == 1 && m->linear.y == 2 && m->linear.z == 3 &&
               m->angular.x == 4 && m->angular.y == 5 && m->angular.z == 6.5;
      },
      [&] {
        osc::Message m("/roc/pub");
        m.add("/osc_test/twist").add("geometry_msgs/msg/Twist");
        m.add(1).add(2).add(3).add(4).add(5).add(6.5f);
        app.send(bridge, m);
      }),
    "/roc/pub fills a geometry_msgs/Twist field by field");

  check(
    eventually(
      [&] {
        const auto m = pose.get();
        return m && m->pose.position.x == 1 && m->pose.position.z == 3 &&
               m->pose.orientation.w == 1 && m->header.stamp.sec > 0;
      },
      [&] {
        osc::Message m("/roc/pub");
        m.add("/osc_test/pose").add("geometry_msgs/msg/PoseStamped");
        m.add(1).add(2).add(3).add(0).add(0).add(0).add(1);
        app.send(bridge, m);
      }),
    "a header takes no values and is stamped");

  check(
    eventually(
      [&] {const auto m = point.get(); return m && m->x == 1 && m->y == 2 && m->z == 3;},
      [&] {
        osc::Message m("/osc_test/point");
        m.add(1).add(2).add(3);
        app.send(bridge, m);
      }),
    "a topic that exists keeps its type (geometry_msgs/Point)");

  check(
    eventually(
      [&] {const auto m = declared.get(); return m && m->x == 4 && m->y == 5 && m->z == 6;},
      [&] {
        osc::Message m("/osc_test/declared");
        m.add(4).add(5).add(6);
        app.send(bridge, m);
      }),
    "--type gives a topic its type (geometry_msgs/Vector3)");

  // ── what cannot be published is said, not dropped silently ──────────────
  {
    drain(app);
    osc::Message m("/roc/pub");
    m.add("/osc_test/twist").add("geometry_msgs/msg/Twist");
    m.add(1).add(2).add(3).add(4).add(5).add(6).add(7);
    app.send(bridge, m);
    const bool got = wait_osc(app, "/roc/error", 3000, reply);
    check(
      got && reply.args.size() == 1 && reply.args[0].s.find("7 values") != std::string::npos,
      "too many values: /roc/error says so");

    std::this_thread::sleep_for(150ms);     // error replies are limited per tick
    osc::Message unknown("/roc/pub");
    unknown.add("/osc_test/unknown").add("no_such_package/msg/Nothing").add(1);
    app.send(bridge, unknown);
    check(wait_osc(app, "/roc/error", 3000, reply), "an unknown type: /roc/error");

    std::this_thread::sleep_for(150ms);
    osc::Message other("/roc/pub");
    other.add("/osc_test/twist").add("std_msgs/msg/String").add("text");
    app.send(bridge, other);
    const bool refused = wait_osc(app, "/roc/error", 3000, reply);
    check(
      refused && reply.args.size() == 1 &&
      reply.args[0].s.find("geometry_msgs/msg/Twist") != std::string::npos,
      "a second type for a topic: /roc/error names the first");
  }

  // Names ROS does not accept, in every place a name can arrive.
  {
    std::this_thread::sleep_for(150ms);
    drain(app);
    osc::Message plain("/osc_test/1bad");
    plain.add(1);
    app.send(bridge, plain);
    check(wait_osc(app, "/roc/error", 3000, reply), "a bad topic name as address: /roc/error");

    std::this_thread::sleep_for(150ms);
    osc::Message subscribe("/roc/sub");
    subscribe.add("/osc_test/bad name");
    app.send(bridge, subscribe);
    check(wait_osc(app, "/roc/error", 3000, reply), "a bad topic name in /roc/sub: /roc/error");

    std::this_thread::sleep_for(150ms);
    osc::Message typed("/roc/pub");
    typed.add("/osc_test/2bad").add("std_msgs/msg/String").add("x");
    app.send(bridge, typed);
    check(wait_osc(app, "/roc/error", 3000, reply), "a bad topic name in /roc/pub: /roc/error");

    app.send(bridge, osc::Message("/roc/ping"));
    check(wait_osc(app, "/roc/pong", 3000, reply), "after bad names the bridge still answers");
  }

  // ── ROS -> OSC ──────────────────────────────────────────────────────────
  geometry_msgs::msg::Twist out;
  out.linear.x = 1.5;
  out.linear.y = -2;
  out.angular.z = 0.25;
  {
    osc::Message subscribe("/roc/sub");
    subscribe.add("/osc_test/out");
    bool got = false;
    for (int attempt = 0; attempt < 200 && !got; ++attempt) {
      app.send(bridge, subscribe);
      pub_out->publish(out);
      got = wait_osc(app, "/osc_test/out", 100, reply);
    }
    check(
      got && reply.args.size() == 6 && about(reply.args[0].number(), 1.5) &&
      about(reply.args[1].number(), -2) && about(reply.args[5].number(), 0.25),
      "/roc/sub delivers a topic, fields in order");

    // A port in the request sends the topic there.
    osc::Message subscribe2("/roc/sub");
    subscribe2.add("/osc_test/out").add(static_cast<int>(app2.port()));
    got = false;
    for (int attempt = 0; attempt < 100 && !got; ++attempt) {
      app.send(bridge, subscribe2);
      pub_out->publish(out);
      got = wait_osc(app2, "/osc_test/out", 100, reply);
    }
    check(got, "/roc/sub <topic> <port> delivers to that port");
  }

  {
    roc_interfaces::msg::Osc carried;
    carried.address = "/elsewhere";
    carried.types = "sif";
    carried.strings = {"a"};
    carried.numbers = {2, 0.25};
    osc::Message subscribe("/roc/sub");
    subscribe.add("/osc_test/out_mixed");
    bool got = false;
    for (int attempt = 0; attempt < 200 && !got; ++attempt) {
      app.send(bridge, subscribe);
      pub_out_mixed->publish(carried);
      got = wait_osc(app, "/osc_test/out_mixed", 100, reply);
    }
    check(
      got && reply.args.size() == 3 && reply.args[0].s == "a" &&
      reply.args[1].type == osc::Argument::Type::Int && reply.args[1].i == 2 &&
      reply.args[2].type == osc::Argument::Type::Float && about(reply.args[2].f, 0.25),
      "roc_interfaces/Osc goes out as the OSC message it describes");
  }

  // A topic that is asked for before anybody publishes it.
  {
    osc::Message subscribe("/roc/sub");
    subscribe.add("/osc_test/late");
    app.send(bridge, subscribe);
    std::this_thread::sleep_for(300ms);
    auto pub_late = node->create_publisher<std_msgs::msg::String>("/osc_test/late", 10);
    std_msgs::msg::String late;
    late.data = "late";
    bool got = false;
    for (int attempt = 0; attempt < 200 && !got; ++attempt) {
      app.send(bridge, subscribe);
      pub_late->publish(late);
      got = wait_osc(app, "/osc_test/late", 100, reply);
    }
    check(got && reply.args.size() == 1 && reply.args[0].s == "late",
      "a topic asked for before it existed arrives once it does");
  }

  // The type of a topic that goes out: what the request states counts when
  // nothing else says it, and what cannot be done is said.
  {
    osc::Message plain("/roc/sub");
    plain.add("/osc_test/typed_later");
    osc::Message typed("/roc/sub");
    typed.add("/osc_test/typed_later").add("std_msgs/msg/String");
    app.send(bridge, plain);
    std::this_thread::sleep_for(300ms);
    const bool waiting = node->count_subscribers("/osc_test/typed_later") == 0;
    const bool taken = eventually(
      [&] {return node->count_subscribers("/osc_test/typed_later") == 1;},
      [&] {app.send(bridge, typed);}, 10);
    check(waiting && taken, "a topic waiting for its type takes one stated later");

    osc::Message wrong("/roc/sub");
    wrong.add("/osc_test/corrected").add("no_such_package/msg/Nothing");
    osc::Message right("/roc/sub");
    right.add("/osc_test/corrected").add("std_msgs/msg/String");
    drain(app);
    app.send(bridge, wrong);
    check(wait_osc(app, "/roc/error", 3000, reply) && reply.args.size() == 1 &&
      reply.args[0].s.find("no_such_package") != std::string::npos,
      "/roc/sub with a type this ROC does not have: /roc/error");
    check(
      eventually(
        [&] {return node->count_subscribers("/osc_test/corrected") == 1;},
        [&] {app.send(bridge, right);}, 10),
      "and the right type in a later request is taken");

    // /osc_test/out is a Twist by now.
    osc::Message keep("/roc/sub");
    keep.add("/osc_test/out");
    osc::Message other("/roc/sub");
    other.add("/osc_test/out").add("std_msgs/msg/String");
    bool told = false;
    for (int attempt = 0; attempt < 30 && !told; ++attempt) {
      app.send(bridge, keep);
      std::this_thread::sleep_for(50ms);
      drain(app);
      app.send(bridge, other);
      told = wait_osc(app, "/roc/error", 300, reply) && reply.args.size() == 1 &&
        reply.args[0].s.find("geometry_msgs/msg/Twist") != std::string::npos;
    }
    check(told, "/roc/sub with a type the topic does not have: /roc/error");
  }

  // A type stated when a topic was asked for is also the type the bridge
  // publishes the topic with, so that the topic has one type.
  {
    osc::Message subscribe("/roc/sub");
    subscribe.add("/osc_test/asked_as").add("geometry_msgs/msg/Vector3");
    osc::Message values("/osc_test/asked_as");
    values.add(1.0).add(2.0).add(3.0);
    std::vector<std::string> types;
    const bool there = eventually(
      [&] {
        const auto graph = node->get_topic_names_and_types();
        const auto found = graph.find("/osc_test/asked_as");
        types = found == graph.end() ? std::vector<std::string>() : found->second;
        return node->count_publishers("/osc_test/asked_as") == 1 &&
               node->count_subscribers("/osc_test/asked_as") == 1;
      },
      [&] {
        app.send(bridge, subscribe);
        std::this_thread::sleep_for(50ms);
        app.send(bridge, values);
      }, 10);
    check(there && types.size() == 1 && types[0] == "geometry_msgs/msg/Vector3",
      "a topic asked for with a type is published with that type");
  }

  // The bridge leaves its own publisher out when it looks for the type of a
  // topic, and only that: here it publishes numbers itself, and a node
  // publishes a Point on the same topic.  The application gets the Point.
  {
    osc::Message own("/osc_test/both_ways");
    own.add(1.0).add(2.0);
    app.send(bridge, own);
    auto pub_both = node->create_publisher<geometry_msgs::msg::Point>("/osc_test/both_ways", 10);
    geometry_msgs::msg::Point where;
    where.x = 7;
    where.y = 8;
    where.z = 9;
    osc::Message subscribe("/roc/sub");
    subscribe.add("/osc_test/both_ways");
    bool got = false;
    for (int attempt = 0; attempt < 100 && !got; ++attempt) {
      app.send(bridge, subscribe);
      pub_both->publish(where);
      osc::Message heard;
      const auto deadline = Clock::now() + 100ms;
      while (!got && Clock::now() < deadline) {
        // The application also hears its own two numbers; those are not it.
        got = wait_osc(app, "/osc_test/both_ways", 30, heard) && heard.args.size() == 3 &&
          about(heard.args[0].number(), 7) && about(heard.args[2].number(), 9);
      }
    }
    check(got, "the type of a topic is the other nodes', not the bridge's own");
  }

  // A second roc osc is a node with the bridge's name.  What such a node
  // publishes still tells the bridge the type of the topic.
  {
    auto twin = std::make_shared<rclcpp::Node>("roc_osc");
    auto pub_twin = twin->create_publisher<std_msgs::msg::String>("/osc_test/twin", 10);
    std_msgs::msg::String said;
    said.data = "twin";
    osc::Message subscribe("/roc/sub");
    subscribe.add("/osc_test/twin");
    bool got = false;
    for (int attempt = 0; attempt < 100 && !got; ++attempt) {
      app.send(bridge, subscribe);
      pub_twin->publish(said);
      got = wait_osc(app, "/osc_test/twin", 100, reply);
    }
    check(got && reply.args.size() == 1 && reply.args[0].s == "twin",
      "a topic of another node with the bridge's name arrives");
  }

  {
    app.send(bridge, osc::Message("/roc/topics"));
    const bool got = wait_osc(app, "/roc/topics", 3000, reply);
    bool listed = false;
    for (size_t n = 0; got && n + 1 < reply.args.size(); n += 2) {
      listed = listed || (reply.args[n].s == "/osc_test/out" &&
        reply.args[n + 1].s == "geometry_msgs/msg/Twist");
    }
    check(listed, "/roc/topics lists the topics with their types");
  }

  // /roc/unsub stops one destination; the other, kept alive, still gets it.
  {
    osc::Message unsubscribe("/roc/unsub");
    unsubscribe.add("/osc_test/out");
    osc::Message keep("/roc/sub");
    keep.add("/osc_test/out").add(static_cast<int>(app2.port()));
    app.send(bridge, unsubscribe);
    app.send(bridge, keep);
    std::this_thread::sleep_for(300ms);
    drain(app);
    drain(app2);
    bool app_got = false;
    bool app2_got = false;
    for (int n = 0; n < 8; ++n) {
      app.send(bridge, keep);
      pub_out->publish(out);
      app_got = app_got || wait_osc(app, "/osc_test/out", 60, reply);
      app2_got = app2_got || wait_osc(app2, "/osc_test/out", 60, reply);
    }
    check(!app_got && app2_got, "/roc/unsub stops the topic for that port only");

    // A request that is not repeated runs out (--lease 1).
    std::this_thread::sleep_for(1800ms);
    drain(app2);
    bool after = false;
    for (int n = 0; n < 6; ++n) {
      pub_out->publish(out);
      after = after || wait_osc(app2, "/osc_test/out", 80, reply);
    }
    check(!after, "a /roc/sub that is not repeated ends after the lease");
  }

  // ── the program with the fixed port ─────────────────────────────────────
  {
    std_msgs::msg::Float64MultiArray set_tempo;
    set_tempo.data = {128, 0.5};
    bool got = false;
    for (int attempt = 0; attempt < 200 && !got; ++attempt) {
      pub_set_tempo->publish(set_tempo);
      got = wait_osc(fake, "/fake/song/set/tempo", 100, reply);
    }
    check(
      got && reply.args.size() == 2 && reply.args[0].type == osc::Argument::Type::Int &&
      reply.args[0].i == 128 && reply.args[1].type == osc::Argument::Type::Float &&
      about(reply.args[1].f, 0.5),
      "a topic under the peer's prefix reaches the peer; whole numbers as integers");

    // A question: an empty message on the topic of the answer.
    got = false;
    for (int attempt = 0; attempt < 200 && !got; ++attempt) {
      pub_get_tempo->publish(std_msgs::msg::Float64MultiArray());
      got = wait_osc(fake, "/fake/song/get/tempo", 100, reply);
    }
    check(got && reply.args.empty(), "a question without values reaches the peer");
    std::this_thread::sleep_for(300ms);
    drain(fake);

    // The answer comes in on the peer's reply port and becomes a topic...
    osc::Message answer("/fake/song/get/tempo");
    answer.add(120.0f);
    osc::Message name("/fake/track/get/name");
    name.add(0).add("Bass");
    check(
      eventually(
        [&] {
          const auto m = tempo.get();
          return m && m->data.size() == 1 && m->data[0] == 120;
        },
        [&] {fake.send(bridge_peer_side, answer);}),
      "what the peer sends is published (numbers)");
    check(
      eventually(
        [&] {
          const auto m = track_name.get();
          return m && m->types == "is" && m->strings.size() == 1 && m->strings[0] == "Bass";
        },
        [&] {fake.send(bridge_peer_side, name);}),
      "what the peer sends is published (a number and a text)");

    // ...and does not travel back to the peer, although the bridge is
    // subscribed to that topic for the questions.
    bool echoed = false;
    const auto until = Clock::now() + 800ms;
    std::vector<osc::Message> messages;
    while (Clock::now() < until) {
      if (fake.receive(messages, 50) > 0) {
        for (const auto & message : messages) {
          echoed = echoed || (message.address == "/fake/song/get/tempo" && !message.args.empty());
        }
      }
    }
    check(!echoed, "the peer does not get its own answer back");

    // Between OSC programs, with no ROS node in the path: the application
    // drives the peer, and hears it.
    osc::Message volume("/fake/track/set/volume");
    volume.add(0).add(0.8f);
    bool reached = false;
    for (int attempt = 0; attempt < 50 && !reached; ++attempt) {
      app.send(bridge, volume);
      reached = wait_osc(fake, "/fake/track/set/volume", 100, reply);
    }
    check(
      reached && reply.args.size() == 2 && reply.args[0].type == osc::Argument::Type::Int &&
      reply.args[0].i == 0 && about(reply.args[1].number(), 0.8),
      "an application's message under the prefix reaches the peer");

    osc::Message listen("/roc/sub");
    listen.add("/fake/song/get/beat");
    osc::Message beat("/fake/song/get/beat");
    beat.add(4);
    reached = false;
    for (int attempt = 0; attempt < 50 && !reached; ++attempt) {
      app.send(bridge, listen);
      fake.send(bridge_peer_side, beat);
      reached = wait_osc(app, "/fake/song/get/beat", 100, reply);
    }
    check(
      reached && reply.args.size() == 1 && about(reply.args[0].number(), 4),
      "what the peer sends reaches an application that asked for it");

    // A question and its answer share an address but not a shape: the
    // question fixes no type the answer would not fit.
    osc::Message clip_request("/roc/sub");
    clip_request.add("/fake/clip/get/name");
    osc::Message clip_question("/fake/clip/get/name");
    clip_question.add(0).add(1);
    osc::Message clip_answer("/fake/clip/get/name");
    clip_answer.add(0).add(1).add("Intro");
    reached = false;
    bool heard_question = false;
    for (int attempt = 0; attempt < 50 && !reached; ++attempt) {
      app.send(bridge, clip_request);
      app.send(bridge, clip_question);
      osc::Message question;
      if (wait_osc(fake, "/fake/clip/get/name", 100, question) && question.args.size() == 2) {
        fake.send(bridge_peer_side, clip_answer);
      }
      osc::Message heard;
      while (!reached && wait_osc(app, "/fake/clip/get/name", 60, heard)) {
        heard_question = heard_question || heard.args.size() != 3;
        if (heard.args.size() == 3) {
          reply = heard;
          reached = true;
        }
      }
    }
    check(
      reached && reply.args.size() == 3 && reply.args[1].number() == 1 &&
      reply.args[2].s == "Intro",
      "an answer with a text follows a question with numbers on one address");
    check(!heard_question, "under the prefix an application hears the peer, not the questions");

    // The same for questions a ROS node asks: the node publishes empty
    // messages on /fake/song/get/tempo, the application listens there.
    osc::Message tempo_request("/roc/sub");
    tempo_request.add("/fake/song/get/tempo");
    osc::Message tempo_answer("/fake/song/get/tempo");
    tempo_answer.add(98.0f);
    bool got_answer = false;
    bool got_question = false;
    for (int attempt = 0; attempt < 30; ++attempt) {
      app.send(bridge, tempo_request);
      pub_get_tempo->publish(std_msgs::msg::Float64MultiArray());
      fake.send(bridge_peer_side, tempo_answer);
      osc::Message heard;
      while (wait_osc(app, "/fake/song/get/tempo", 40, heard)) {
        got_answer = got_answer || (heard.args.size() == 1 && about(heard.args[0].number(), 98));
        got_question = got_question || heard.args.empty();
      }
    }
    check(got_answer && !got_question, "nor the questions of a ROS node");

    // As on a ROS graph, an application that asked for a topic also gets
    // what it publishes there itself.
    osc::Message loop_request("/roc/sub");
    loop_request.add("/osc_test/loop");
    osc::Message loop("/osc_test/loop");
    loop.add(1).add(2);
    reached = false;
    for (int attempt = 0; attempt < 50 && !reached; ++attempt) {
      app.send(bridge, loop_request);
      app.send(bridge, loop);
      reached = wait_osc(app, "/osc_test/loop", 100, reply);
    }
    check(reached && reply.args.size() == 2, "an application hears its own topic if it asks for it");

    // A name ROS cannot use is dropped; the peer gets no /roc/error.
    osc::Message bad("/fake/1bad");
    bad.add(1);
    fake.send(bridge_peer_side, bad);
    check(!wait_osc(fake, "/roc/error", 500, reply), "a peer is not sent /roc/error");
  }

  // ── a single message ────────────────────────────────────────────────────
  {
    osc::Message single("/osc_test/once");
    single.add("only once");
    app.send(bridge, single);
    check(
      eventually([&] {const auto m = once.get(); return m && m->data == "only once";}, nullptr, 5),
      "a message sent once arrives");
    check(once.count() == 1, "and arrives once");

    // Sent before its subscriber exists: it waits for the subscriber...
    Latest<std_msgs::msg::String> held;
    osc::Message early("/osc_test/held");
    early.add("held");
    app.send(bridge, early);
    std::this_thread::sleep_for(300ms);
    auto sub_held = node->create_subscription<std_msgs::msg::String>(
      "/osc_test/held", 10, [&](const std_msgs::msg::String & m) {held.set(m);});
    check(
      eventually([&] {const auto m = held.get(); return m && m->data == "held";}, nullptr, 5),
      "a message sent before its subscriber exists is kept for it");
    std::this_thread::sleep_for(300ms);
    check(held.count() == 1, "and delivered once");

    // ...but not for longer than two seconds.
    Latest<std_msgs::msg::String> expired;
    osc::Message stale("/osc_test/expired");
    stale.add("stale");
    app.send(bridge, stale);
    std::this_thread::sleep_for(2600ms);
    auto sub_expired = node->create_subscription<std_msgs::msg::String>(
      "/osc_test/expired", 10, [&](const std_msgs::msg::String & m) {expired.set(m);});
    std::this_thread::sleep_for(1200ms);
    check(expired.count() == 0, "a message older than two seconds is not delivered late");
  }

  // ── done ────────────────────────────────────────────────────────────────
  app.send(bridge, osc::Message("/roc/quit"));

  executor.cancel();
  spinner.join();
  rclcpp::shutdown();
  if (failures != 0) {
    std::fprintf(stderr, "[osc_bridge_test] %d step(s) failed\n", failures);
    return 1;
  }
  std::fprintf(stderr, "[osc_bridge_test] ok\n");
  return 0;
}
