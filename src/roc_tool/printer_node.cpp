// printer_node.cpp — "roc printer": printer_stream.hpp on the graph.
//
//   /printer/start    any message    home and heat
//   /printer/path     numbers        points: x y z area speed, x y z area ...
//   /printer/finish   any message    print what is buffered, then end
//   /printer/stop     any message    end now
//
//   /printer/state    text           idle, heating, ready, printing, holding,
//                                    ending or fault; once a second and on change
//   /printer/message  text           why, and why points were refused
//   /printer/status   numbers        five times a second;
//                                    state 0-6, x y z of the nozzle, nozzle and
//                                    bed temperature, seconds in the buffer,
//                                    points accepted, points refused
//
// All but the two texts are std_msgs/msg/Float64MultiArray, the type "roc
// osc" gives to a message with only numbers or nothing.  So a program that
// speaks OSC can print without any set-up.
//
// Everything runs on one thread: callbacks and the stream never overlap.

#include "printer_node.hpp"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "rclcpp/rclcpp.hpp"
#include "std_msgs/msg/float64_multi_array.hpp"
#include "std_msgs/msg/string.hpp"

#include "printer_sim.hpp"
#include "printer_stream.hpp"

using namespace std::chrono_literals;

namespace roc
{
namespace tool
{

namespace
{

using Numbers = std_msgs::msg::Float64MultiArray;
using Text = std_msgs::msg::String;
using printer::State;

constexpr size_t kValuesPerPoint = 5;
constexpr size_t kMaxPoints = 4096;       // in one message

double seconds()
{
  static const auto begin = std::chrono::steady_clock::now();
  return std::chrono::duration<double>(std::chrono::steady_clock::now() - begin).count();
}

void usage()
{
  std::fprintf(
    stderr,
    "usage: roc printer --simulate [options]\n"
    "  Prints a path while it is still being made: points that arrive on\n"
    "  /printer/path go to a 3D printer with Marlin.  Only a simulated printer\n"
    "  so far; this program cannot reach a real one.\n"
    "options:\n"
    "  --simulate                 required: a printer in memory, heats in seconds\n"
    "  --nozzle <degrees>         default 210, at most 260\n"
    "  --bed <degrees>            default 60, at most 110\n"
    "  --lead <seconds>           path to collect before it moves (default 1.5)\n"
    "  --hold <seconds>           how long to wait, lifted, when points stop\n"
    "                             coming, before the print is ended (default 20)\n");
}

}  // namespace

int run_printer(const std::vector<std::string> & arguments)
{
  printer::Settings settings;
  bool simulate = false;
  bool allow_quit = false;
  for (size_t i = 0; i < arguments.size(); ++i) {
    const std::string & argument = arguments[i];
    double * value =
      argument == "--nozzle" ? &settings.nozzle :
      argument == "--bed" ? &settings.bed :
      argument == "--lead" ? &settings.lead :
      argument == "--hold" ? &settings.hold_timeout : nullptr;
    if (value != nullptr && i + 1 < arguments.size()) {
      const std::string & text = arguments[++i];
      char * end = nullptr;
      *value = std::strtod(text.c_str(), &end);
      if (text.empty() || *end != '\0') {
        std::fprintf(stderr, "roc printer: '%s' is not a number\n", text.c_str());
        return 2;
      }
    } else if (argument == "--simulate") {
      simulate = true;
    } else if (argument == "--allow-quit") {
      allow_quit = true;                  // for the tests: /printer/quit ends the program
    } else if (argument == "-h" || argument == "--help") {
      usage();
      return 0;
    } else {
      std::fprintf(stderr, "roc printer: do not understand '%s'\n", argument.c_str());
      usage();
      return 2;
    }
  }
  if (!simulate) {
    std::fprintf(stderr, "roc printer: only --simulate exists so far\n");
    usage();
    return 2;
  }
  const std::string wrong = printer::check_settings(settings);
  if (!wrong.empty()) {
    std::fprintf(stderr, "roc printer: %s\n", wrong.c_str());
    return 2;
  }

  printer::SimulatedMarlin machine;
  printer::PrinterStream stream(machine, settings);

  auto node = std::make_shared<rclcpp::Node>("roc_printer");
  const auto latched = rclcpp::QoS(1).transient_local();
  auto state_out = node->create_publisher<Text>("/printer/state", latched);
  auto message_out = node->create_publisher<Text>("/printer/message", 10);
  auto status_out = node->create_publisher<Numbers>("/printer/status", 10);

  const auto say = [&](const std::string & text) {
      std::fprintf(stderr, "[roc printer] %s\n", text.c_str());
      Text message;
      message.data = text;
      message_out->publish(message);
    };
  // A stream that goes wrong goes wrong a hundred times a second.
  double refused_at = -10;
  const auto refused = [&](const std::string & reason) {
      if (!reason.empty() && seconds() - refused_at >= 1) {
        refused_at = seconds();
        say("refused: " + reason);
      }
    };
  const auto answer = [&](const std::string & reason) {
      if (!reason.empty()) {
        say(reason);
      }
    };

  bool quit = false;
  std::vector<rclcpp::SubscriptionBase::SharedPtr> subscriptions;
  const auto listen = [&](const char * topic, size_t depth, auto callback) {
      subscriptions.push_back(node->create_subscription<Numbers>(topic, depth, callback));
    };
  listen("/printer/start", 1, [&](Numbers::ConstSharedPtr) {answer(stream.start(seconds()));});
  listen("/printer/finish", 1, [&](Numbers::ConstSharedPtr) {answer(stream.finish(seconds()));});
  listen("/printer/stop", 1, [&](Numbers::ConstSharedPtr) {answer(stream.stop(seconds()));});
  listen(
    "/printer/path", 100, [&](Numbers::ConstSharedPtr message) {
      const std::vector<double> & v = message->data;
      if (v.empty() || v.size() % kValuesPerPoint != 0 || v.size() / kValuesPerPoint > kMaxPoints) {
        refused("a path is x y z area speed for every point");
        return;
      }
      for (size_t i = 0; i < v.size(); i += kValuesPerPoint) {
        refused(stream.add({v[i], v[i + 1], v[i + 2], v[i + 3], v[i + 4]}));
      }
    });
  if (allow_quit) {
    listen("/printer/quit", 1, [&](Numbers::ConstSharedPtr) {quit = true;});
  }

  std::fprintf(
    stderr, "[roc printer] SIMULATED printer, nozzle %g, bed %g; waiting for /printer/start\n",
    settings.nozzle, settings.bed);

  State shown = State::Fault;
  double state_at = -10;
  double status_at = -10;
  const auto turn = [&] {
      const double now = seconds();
      machine.advance(now);
      stream.step(now);
    };
  while (rclcpp::ok() && !quit) {
    rclcpp::spin_some(node);
    turn();
    const double now = seconds();
    if (stream.state() != shown || now - state_at >= 1) {
      if (stream.state() != shown) {
        say(
          std::string(to_string(stream.state())) +
          (stream.message().empty() ? "" : ": " + stream.message()));
        if (stream.state() == State::Idle && stream.accepted() > 0) {
          char text[200];
          std::snprintf(
            text, sizeof(text),
            "simulation: %.0f mm printed, %.1f mm high, %zu pause(s), "
            "nozzle at rest on the part for at most %.2f s, %zu collision(s)",
            machine.printed(), machine.part_height(), stream.holds(), machine.longest_rest(),
            machine.collisions());
          say(text);
        }
      }
      shown = stream.state();
      state_at = now;
      Text message;
      message.data = to_string(shown);
      state_out->publish(message);
    }
    if (now - status_at >= 0.2) {
      status_at = now;
      Numbers status;
      // The position is where the nozzle is, not where it was told to go.
      status.data = {
        static_cast<double>(stream.state()), machine.x(), machine.y(), machine.z(),
        stream.nozzle(), stream.bed(), stream.buffered(),
        static_cast<double>(stream.accepted()), static_cast<double>(stream.rejected())};
      status_out->publish(status);
    }
    std::this_thread::sleep_for(2ms);
  }

  // Never leave it hot.  Closing the window ends this program at once; then
  // the printer's own watchdog (M85) has to do it.
  if (stream.stop(seconds()).empty()) {
    std::fprintf(stderr, "[roc printer] stopping the printer\n");
    const double deadline = seconds() + 15;
    while (stream.state() == State::Ending && seconds() < deadline) {
      turn();
      std::this_thread::sleep_for(2ms);
    }
  }
  return stream.state() == State::Fault ? 1 : 0;
}

}  // namespace tool
}  // namespace roc
