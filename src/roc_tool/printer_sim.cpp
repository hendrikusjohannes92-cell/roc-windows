// printer_sim.cpp — see printer_sim.hpp.

#include "printer_sim.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace roc
{
namespace printer
{

namespace
{
constexpr double kTick = 0.001;
constexpr size_t kPlannerBlocks = 15;    // BLOCK_BUFFER_SIZE 16, one stays free
constexpr size_t kCommands = 4;          // BUFSIZE
constexpr double kColdLimit = 170;       // EXTRUDE_MINTEMP
constexpr double kFirstMoveDelay = 0.1;  // BLOCK_DELAY_FOR_1ST_MOVE
constexpr double kNear = 0.05;           // mm above the part that still touch it
}  // namespace

SimulatedMarlin::SimulatedMarlin(const SimulationOptions & options)
: options_(options)
{
}

void SimulatedMarlin::write(const std::string & line)
{
  if (cut) {
    return;
  }
  ++lines_;
  if (options_.lose_every != 0 && lines_ % options_.lose_every == 0) {
    return;
  }
  std::string text = line;
  if (options_.damage_every != 0 && lines_ % options_.damage_every == 0 && !text.empty()) {
    text[text.size() / 2] ^= 1;
  }
  arriving_.emplace_back(now_ + options_.latency, text);
}

bool SimulatedMarlin::read(std::string & line)
{
  if (cut || leaving_.empty() || leaving_.front().first > now_) {
    return false;
  }
  line = leaving_.front().second;
  leaving_.pop_front();
  return true;
}

void SimulatedMarlin::say(const std::string & line)
{
  leaving_.emplace_back(now_ + options_.latency, line);
}

void SimulatedMarlin::ok()
{
  ++oks_;
  if (options_.lose_ok_every == 0 || oks_ % options_.lose_ok_every != 0) {
    say("ok");
  }
}

void SimulatedMarlin::halt(const std::string & reason)
{
  say("Error:!! KILL caused by " + reason);
  say("Error:Printer halted. kill() called!");
  halted_ = true;
  nozzle_target_ = bed_target_ = 0;
  planner_.clear();
  commands_.clear();
  current_.clear();
}

void SimulatedMarlin::advance(double now)
{
  if (!running_) {
    now_ = now;                   // switched on now
    moved_at_ = now;
    running_ = true;
  }
  while (now_ + kTick <= now) {
    now_ += kTick;
    tick(kTick);
  }
}

void SimulatedMarlin::receive(const std::string & line)
{
  const auto refuse = [this](const std::string & why) {
      say("Error:" + why + std::to_string(last_number_));
      say("Resend: " + std::to_string(last_number_ + 1));
      say("ok");
    };
  std::string text = line;
  if (!text.empty() && text[0] == 'N') {
    const size_t star = text.rfind('*');
    if (star == std::string::npos) {
      refuse("No Checksum with line number, Last Line: ");
      return;
    }
    unsigned checksum = 0;
    for (size_t i = 0; i < star; ++i) {
      checksum ^= static_cast<unsigned char>(text[i]);
    }
    const long number = std::strtol(text.c_str() + 1, nullptr, 10);
    const bool sets_number = text.find("M110") != std::string::npos;
    if (number != last_number_ + 1 && !sets_number) {
      refuse("Line Number is not Last Line Number+1, Last Line: ");
      return;
    }
    if (std::strtoul(text.c_str() + star + 1, nullptr, 10) != checksum) {
      refuse("checksum mismatch, Last Line: ");
      return;
    }
    last_number_ = number;
    const size_t space = text.find(' ');
    text = space < star ? text.substr(space + 1, star - space - 1) : "";
  }
  commands_.push_back(text);
}

bool SimulatedMarlin::number(char letter, double & value) const
{
  const size_t at = current_.find(std::string(" ") + letter);
  if (at == std::string::npos) {
    return false;
  }
  value = std::strtod(current_.c_str() + at + 2, nullptr);
  return true;
}

void SimulatedMarlin::move()
{
  Block block;
  const char letters[3] = {'X', 'Y', 'Z'};
  const double size[3] = {options_.size_x, options_.size_y, options_.size_z};
  double length = 0;
  bool beyond = false;
  for (int axis = 0; axis < 3; ++axis) {
    double value = 0;
    block.to[axis] = planned_[axis];
    if (number(letters[axis], value)) {
      block.to[axis] = relative_ ? planned_[axis] + value : value;
    }
    if (block.to[axis] < -1e-6 || block.to[axis] > size[axis] + 1e-6) {
      beyond = true;
      block.to[axis] = std::min(std::max(block.to[axis], 0.0), size[axis]);
    }
    length += (block.to[axis] - planned_[axis]) * (block.to[axis] - planned_[axis]);
  }
  length = std::sqrt(length);
  outside_ += beyond ? 1 : 0;
  double value = 0;
  if (number('F', value) && value > 0) {
    feed_ = value / 60;
  }
  if (number('E', value)) {
    block.e = relative_ || relative_e_ ? value : value - planned_e_;
    planned_e_ += block.e;
    if (block.e != 0 && nozzle_ < kColdLimit) {
      say("echo: cold extrusion prevented");
      ++cold_;
      block.e = 0;
    }
  }
  block.duration = (length > 0 ? length : std::fabs(block.e)) / feed_ * options_.slowness;
  if (block.duration <= 0) {
    return;
  }
  if (planner_.empty()) {
    delay_ = kFirstMoveDelay;
  }
  std::copy(block.to, block.to + 3, planned_);
  planner_.push_back(block);
  if (planner_.size() > 2) {
    delay_ = 0;
  }
}

void SimulatedMarlin::execute()
{
  if (current_.empty()) {
    if (commands_.empty()) {
      return;
    }
    current_ = commands_.front();
    commands_.pop_front();
    begun_ = false;
    until_ = 0;
    busy_at_ = now_ + 2;
  }
  if (now_ >= busy_at_) {
    say("echo:busy: processing");
    busy_at_ = now_ + 2;
  }
  const std::string code = current_.substr(0, current_.find(' '));
  double value = 0;
  if (code == "G0" || code == "G1") {
    if (planner_.size() >= kPlannerBlocks) {
      return;                     // waits for room
    }
    move();
  } else if (code == "G28") {
    if (!planner_.empty()) {
      return;
    }
    if (!begun_) {
      begun_ = true;
      until_ = now_ + 5;
      return;
    }
    moved_at_ = now_;
    if (now_ < until_) {
      return;
    }
    for (int axis = 0; axis < 3; ++axis) {
      position_[axis] = planned_[axis] = from_[axis] = 0;
    }
    position_[2] = planned_[2] = from_[2] = options_.size_z;   // this bed homes at the bottom
    top_ = -1;
    printed_ = plastic_ = rest_ = longest_rest_ = 0;
    collisions_ = outside_ = cold_ = 0;
  } else if (code == "M410") {
    if (!begun_) {
      begun_ = true;
      planner_.clear();
      block_time_ = 0;
      std::copy(position_, position_ + 3, planned_);
      std::copy(position_, position_ + 3, from_);
      until_ = now_ + 1;          // Planner::quick_stop(): cleaning_buffer_counter
    }
    if (now_ < until_) {
      return;
    }
  } else if (code == "M104" || code == "M109") {
    if (number('S', value)) {
      nozzle_target_ = value;
    }
    if (code == "M109" && nozzle_ < nozzle_target_ - 1) {
      moved_at_ = now_;
      return;
    }
  } else if (code == "M140" || code == "M190") {
    if (number('S', value)) {
      bed_target_ = value;
    }
    if (code == "M190" && bed_ < bed_target_ - 1) {
      moved_at_ = now_;
      return;
    }
  } else if (code == "M105") {
    char text[96];
    std::snprintf(
      text, sizeof(text), "ok T:%.1f /%.1f B:%.1f /%.1f @:0 B@:0", nozzle_, nozzle_target_, bed_,
      bed_target_);
    say(text);
    current_.clear();
    return;
  } else if (code == "M85") {
    if (number('S', value)) {
      watchdog_ = value;
      moved_at_ = now_;
    }
  } else if (code == "M112") {
    halt("M112");
    return;
  } else if (code == "G90" || code == "G91") {
    relative_ = code == "G91";
    relative_e_ = relative_;      // as in Marlin: M82 or M83 after it decides again
  } else if (code == "M82" || code == "M83") {
    relative_e_ = code == "M83";
  } else if (code != "M110" && code != "M107") {
    say("echo:Unknown command: \"" + current_ + "\"");
  }
  current_.clear();
  ok();
}

void SimulatedMarlin::tick(double dt)
{
  while (!arriving_.empty() && arriving_.front().first <= now_ && commands_.size() < kCommands) {
    const std::string line = arriving_.front().second;
    arriving_.pop_front();
    if (!halted_) {
      receive(line);
    }
  }
  const auto approach = [dt](double & value, double target, double rate) {
      const double goal = std::max(target, 20.0);
      value += std::min(std::max(goal - value, -rate * dt), rate * dt);
    };
  approach(nozzle_, nozzle_target_, nozzle_target_ > nozzle_ ? options_.nozzle_rate : 2);
  approach(bed_, bed_target_, bed_target_ > bed_ ? options_.bed_rate : 0.2);

  bool still = true;
  if (!halted_) {
    execute();
  }
  if (!planner_.empty()) {
    moved_at_ = now_;
    if (delay_ > 0) {
      delay_ -= dt;
    } else {
      // What is left of the tick after one block belongs to the next.
      double left = dt;
      while (left > 0 && !planner_.empty()) {
        const Block & block = planner_.front();
        if (block_time_ == 0) {
          const bool sideways = std::hypot(block.to[0] - from_[0], block.to[1] - from_[1]) > 1e-9;
          const double lowest = std::min(from_[2], block.to[2]);
          if (top_ >= 0 && (block.to[2] < top_ - 1e-3 || (sideways && lowest < top_ - 1e-3)) &&
            block.to[2] <= from_[2] + 1e-9)
          {
            ++collisions_;
          }
        }
        const double used = std::min(left, block.duration - block_time_);
        block_time_ += used;
        left -= used;
        const double t = block_time_ / block.duration;
        double travelled = 0;
        for (int axis = 0; axis < 3; ++axis) {
          const double value = from_[axis] + (block.to[axis] - from_[axis]) * t;
          travelled += std::fabs(value - position_[axis]);
          position_[axis] = value;
        }
        still = still && travelled < 1e-9;
        if (block_time_ >= block.duration - 1e-12) {
          const double length = std::sqrt(
            std::pow(block.to[0] - from_[0], 2) + std::pow(block.to[1] - from_[1], 2) +
            std::pow(block.to[2] - from_[2], 2));
          const bool sideways = std::hypot(block.to[0] - from_[0], block.to[1] - from_[1]) > 1e-9;
          plastic_ += block.e;
          if (block.e > 0 && sideways) {
            printed_ += length;
            top_ = std::max(top_, block.to[2]);
          }
          std::copy(block.to, block.to + 3, from_);
          planner_.pop_front();
          block_time_ = 0;
        }
      }
    }
  }
  const bool resting = still && nozzle_ >= kColdLimit && top_ >= 0 && position_[2] <= top_ + kNear;
  rest_ = resting ? rest_ + dt : 0;
  longest_rest_ = std::max(longest_rest_, rest_);

  if (!halted_ && watchdog_ > 0 && now_ - moved_at_ > watchdog_) {
    halt("too much inactive time - current command: ");
  }
}

}  // namespace printer
}  // namespace roc
