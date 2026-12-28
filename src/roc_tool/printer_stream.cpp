// printer_stream.cpp — see printer_stream.hpp.
//
// How it talks to Marlin (checked against the source of Marlin 2.1.x):
//
//   - One line at a time: the next goes out after the "ok" of the last.  A G1
//     gets its "ok" once it is in the planner, so the planner still fills up,
//     and a stop never waits behind more than one move.
//   - Heating never uses M109 or M190.  They block the printer's command
//     queue, and with it a stop, until the temperature is reached.  The
//     targets are set with M104 and M140 and the temperatures are polled.
//   - M85 S<n> is the watchdog.  Marlin switches its heaters off when it has
//     had no move for n seconds, and every M85 restarts that time.  It is
//     repeated all the time, so if this program or the cable dies, the
//     printer switches off by itself.  Marlin does not lift the nozzle then.
//   - M410 (quick stop) drops all moves and then refuses new ones for one
//     second, during which the nozzle rests where it is.  So only stop() uses
//     it; finish() and running out of points end with a queued lift.

#include "printer_stream.hpp"

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>

namespace roc
{
namespace printer
{

namespace
{

constexpr double kPi = 3.14159265358979323846;
constexpr double kMinSegment = 0.2;      // mm; closer points are skipped
constexpr double kMinDuration = 0.015;   // s per move, so that a serial line keeps up
constexpr double kMaxPiece = 0.1;        // s per G1; longer moves are divided
constexpr double kZSpeed = 15;           // mm/s
constexpr double kMinSpeed = 1;          // mm/s
constexpr double kLiftMargin = 0.2;      // s before the last move ends
constexpr double kSilence = 3;           // s; Marlin says "busy" every 2 s
constexpr int kMaxRepeats = 4;
constexpr double kWaitHeight = 20;       // mm above the bed while heating
constexpr double kTolerance = 1e-6;
constexpr size_t kHistory = 16;

std::string format(const char * text, ...)
{
  char buffer[200];
  va_list arguments;
  va_start(arguments, text);
  std::vsnprintf(buffer, sizeof(buffer), text, arguments);
  va_end(arguments);
  return buffer;
}

double distance(const Point & a, const Point & b)
{
  return std::sqrt(
    (a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z));
}

bool starts_with(const std::string & text, const char * start)
{
  return text.rfind(start, 0) == 0;
}

}  // namespace

std::string check_settings(const Settings & s)
{
  const auto within = [](double value, double low, double high) {
      return value >= low && value <= high;      // false for NaN as well
    };
  if (!within(s.nozzle, 170, kNozzleCeiling)) {
    return format("the nozzle temperature goes from 170 to %g", kNozzleCeiling);
  }
  if (!within(s.bed, 0, kBedCeiling)) {
    return format("the bed temperature goes from 0 to %g", kBedCeiling);
  }
  if (!within(s.size_x, 20, 1000) || !within(s.size_y, 20, 1000) || !within(s.size_z, 40, 1000)) {
    return "the build volume goes from 20 x 20 x 40 to 1000 mm";
  }
  if (!within(s.max_speed, kMinSpeed, 200) || !within(s.travel_speed, 10, 300)) {
    return "the speed goes from 1 to 200 mm/s, for travel from 10 to 300";
  }
  if (!within(s.max_flow, 0.1, 30) || !within(s.max_area, 0.01, 5) || !within(s.filament, 1, 4)) {
    return "the flow goes from 0.1 to 30 mm3/s, the line from 0.01 to 5 mm2, the filament from 1 to 4 mm";
  }
  if (!within(s.ahead, 0.3, 2) || !within(s.lead, s.ahead, 60) ||
    !within(s.max_buffer, s.lead + 1, 600))
  {
    return "the lead goes from 0.5 s to one second less than the buffer";
  }
  // The watchdog must outlast the longest single command, homing included.
  if (!within(s.watchdog, 20, 120) || !within(s.hold_timeout, 1, 60) ||
    !within(s.ready_timeout, 1, 1800))
  {
    return "the watchdog goes from 20 to 120 s, the hold from 1 to 60 s";
  }
  if (!within(s.hop, 0.5, 10) || !within(s.retract, 0, 12) || !within(s.retract_speed, 5, 50) ||
    !within(s.first_layer, 0.05, 1) || !within(s.max_rise, 0.05, 3))
  {
    return "the lift goes from 0.5 to 10 mm, the retraction from 0 to 12 mm";
  }
  return "";
}

const char * to_string(State state)
{
  switch (state) {
    case State::Idle: return "idle";
    case State::Heating: return "heating";
    case State::Ready: return "ready";
    case State::Printing: return "printing";
    case State::Holding: return "holding";
    case State::Ending: return "ending";
    case State::Fault: return "fault";
  }
  return "?";
}

PrinterStream::PrinterStream(Link & link, const Settings & settings)
: link_(link), settings_(settings)
{
}

// ── what comes in ─────────────────────────────────────────────────────────

std::string PrinterStream::start(double now)
{
  if (state_ != State::Idle) {
    return format("cannot start: the printer is %s", to_string(state_));
  }
  const std::string wrong = check_settings(settings_);
  if (!wrong.empty()) {
    return wrong;
  }
  clear_path();
  finish_ = false;
  homed_ = false;
  nozzle_on_ = false;
  hot_since_ = -1;
  started_ = false;
  lifted_ = sent_lifted_ = false;
  top_ = -1;
  accepted_ = rejected_ = holds_ = 0;
  outbox_.clear();

  push("M110 N0");
  push(format("M85 S%.0f", settings_.watchdog));
  push("M104 S0");
  push("M107");
  push("G90");
  push("M83");                              // the filament axis is relative
  push(format("M140 S%.0f", settings_.bed));
  push("G28");
  // Every printer homes in another corner; from here on the place is known.
  position_.x = settings_.size_x / 2;
  position_.y = settings_.size_y / 2;
  push(
    format("G0 X%.3f Y%.3f F%.0f", position_.x, position_.y, settings_.travel_speed * 60),
    std::hypot(position_.x, position_.y) / settings_.travel_speed);
  push(format("G0 Z%.3f F%.0f", kWaitHeight, kZSpeed * 60), settings_.size_z / kZSpeed);
  height_ = kWaitHeight;
  next_watchdog_ = now + settings_.watchdog / 6;
  next_poll_ = now + 1;
  bed_ = nozzle_ = 0;
  enter(State::Heating, "homing and heating the bed", now);
  return "";
}

std::string PrinterStream::reject(const std::string & reason)
{
  ++rejected_;
  // The next good point is reached without plastic: a line straight across
  // the gap would not be part of anybody's design.
  gap_ = true;
  return reason;
}

std::string PrinterStream::add(const Point & point)
{
  if (state_ != State::Ready && state_ != State::Printing && state_ != State::Holding) {
    ++rejected_;
    return format("no points are taken while the printer is %s", to_string(state_));
  }
  if (finish_) {
    ++rejected_;
    return "no points are taken after finish";
  }
  for (const double value : {point.x, point.y, point.z, point.area, point.speed}) {
    if (!std::isfinite(value)) {
      return reject("a value is not a number");
    }
  }
  if (point.x < 0 || point.x > settings_.size_x || point.y < 0 || point.y > settings_.size_y) {
    return reject(format("%.1f, %.1f is beside the bed", point.x, point.y));
  }
  // Room for the lift at the end has to remain above the part.
  if (point.z < 0.05 || point.z > settings_.size_z - settings_.hop) {
    return reject(format("a height of %.2f is outside the printer", point.z));
  }
  if (point.area < 0 || point.area > settings_.max_area) {
    return reject(format("a line of %.2f mm2 is too thick or negative", point.area));
  }
  if (point.speed <= 0) {
    return reject("the speed has to be more than 0");
  }
  // The nozzle and what is around it are wider than the line: going below
  // what is printed drives them into the part.
  if (top_ >= 0 && point.z < top_ - kTolerance) {
    return reject(format("a height of %.2f is below the part, which is %.2f high", point.z, top_));
  }
  if (point.area > 0) {
    const double highest = top_ < 0 ? settings_.first_layer : top_ + settings_.max_rise;
    if (point.z > highest + kTolerance) {
      return reject(format("a line at %.2f would hang in the air above %.2f", point.z, highest));
    }
  }

  Segment segment;
  segment.to = point;
  if (!have_tail_ || gap_) {
    segment.to.area = 0;
  }
  // The hot end melts so much and no more; faster only makes a thin line.
  double speed = segment.to.area > 0 ?
    std::min({point.speed, settings_.max_speed, settings_.max_flow / segment.to.area}) :
    settings_.travel_speed;
  speed = std::max(speed, kMinSpeed);
  segment.to.speed = speed;
  if (have_tail_) {
    segment.length = distance(tail_, point);
    segment.duration = segment.length / speed;
    if (segment.length < kMinSegment || segment.duration < kMinDuration) {
      ++accepted_;
      return "";                            // too close: the next one covers it
    }
    if (buffered_ + segment.duration > settings_.max_buffer) {
      return reject(format("the buffer is full (%.0f s)", settings_.max_buffer));
    }
  }
  if (segment.to.area > 0) {
    top_ = std::max(top_, point.z);
  }
  have_tail_ = true;
  gap_ = false;
  tail_ = point;
  buffered_ += segment.duration;
  path_.push_back(segment);
  ++accepted_;
  return "";
}

std::string PrinterStream::finish(double now)
{
  switch (state_) {
    case State::Heating:
      return stop(now);                     // nothing was printed yet
    case State::Ready:
    case State::Printing:
    case State::Holding:
      finish_ = true;
      return "";
    default:
      return format("nothing to finish: the printer is %s", to_string(state_));
  }
}

std::string PrinterStream::stop(double now)
{
  if (state_ == State::Idle || state_ == State::Fault) {
    return format("nothing to stop: the printer is %s", to_string(state_));
  }
  abort("stopped", now);
  return "";
}

// ── what goes out ─────────────────────────────────────────────────────────

void PrinterStream::enter(State state, const std::string & message, double now)
{
  state_ = state;
  message_ = message;
  state_since_ = now;
}

void PrinterStream::fault(const std::string & message, double now)
{
  outbox_.clear();
  clear_path();
  waiting_ = false;
  enter(State::Fault, message, now);
}

void PrinterStream::clear_path()
{
  path_.clear();
  buffered_ = 0;
  have_tail_ = false;
  gap_ = false;
}

void PrinterStream::push(const std::string & text, double duration)
{
  outbox_.push_back({text, duration, lifted_});
}

// In pieces, like the lines: while the planner is full, a stop waits until
// the move under way is done.
void PrinterStream::push_travel(double x, double y, double z)
{
  const double height = z - height_;
  const double across = std::hypot(x - position_.x, y - position_.y);
  const double time = std::max(across / settings_.travel_speed, std::fabs(height) / kZSpeed);
  const int pieces = static_cast<int>(std::ceil(time / kMaxPiece));
  const double speed = std::hypot(across, height) / std::max(time, 1e-9);
  for (int i = 1; i <= pieces; ++i) {
    const double t = static_cast<double>(i) / pieces;
    push(
      format(
        "G0 X%.3f Y%.3f Z%.3f F%.1f", position_.x + (x - position_.x) * t,
        position_.y + (y - position_.y) * t, height_ + height * t, speed * 60),
      time / pieces);
  }
  position_.x = x;
  position_.y = y;
  height_ = z;
}

// Up and back in one move: a retraction on the spot would keep the nozzle on
// the part for a quarter of a second more.
void PrinterStream::push_lift()
{
  if (lifted_) {
    return;
  }
  const double time = std::max(settings_.retract / settings_.retract_speed, settings_.hop / kZSpeed);
  height_ = std::min(height_ + settings_.hop, settings_.size_z);
  lifted_ = true;
  push(
    format("G1 Z%.3f E%.5f F%.1f", height_, -settings_.retract, settings_.hop / time * 60), time);
}

// To the start of a line, over the part, then down.
void PrinterStream::push_approach(const Point & to)
{
  const double above = to.z + settings_.hop;
  if (height_ < above) {
    push_travel(position_.x, position_.y, above);
  }
  push_travel(to.x, to.y, height_);
  push_travel(to.x, to.y, above);
  if (lifted_) {
    const double time = std::max(settings_.retract / settings_.retract_speed, settings_.hop / kZSpeed);
    lifted_ = false;
    push(
      format("G1 Z%.3f E%.5f F%.1f", to.z, settings_.retract, settings_.hop / time * 60), time);
  } else {
    push_travel(to.x, to.y, to.z);
  }
  height_ = to.z;
  position_ = to;
}

void PrinterStream::push_segment(const Segment & segment)
{
  const double filament_area = kPi * settings_.filament * settings_.filament / 4;
  const int pieces = std::max(1, static_cast<int>(std::ceil(segment.duration / kMaxPiece)));
  const Point from = position_;
  for (int i = 1; i <= pieces; ++i) {
    const double t = static_cast<double>(i) / pieces;
    std::string text = format(
      "G1 X%.3f Y%.3f Z%.3f", from.x + (segment.to.x - from.x) * t,
      from.y + (segment.to.y - from.y) * t, from.z + (segment.to.z - from.z) * t);
    if (segment.to.area > 0) {
      text += format(" E%.5f", segment.to.area * segment.length / filament_area / pieces);
    }
    text += format(" F%.1f", segment.to.speed * 60);
    push(text, segment.duration / pieces);
  }
  position_ = segment.to;
  height_ = segment.to.z;
}

// The orderly end: everything already sent is still printed.
void PrinterStream::end(const std::string & message, double now)
{
  clear_path();
  if (started_) {
    push_lift();
  }
  push("M104 S0");
  push("M140 S0");
  push_travel(position_.x, position_.y, std::min(height_ + 10, settings_.size_z));
  push_travel(0, settings_.size_y - 5, height_);
  push("M85 S0");
  enter(State::Ending, message, now);
}

// The immediate end.  The heaters come first: whatever goes wrong after
// this, it cools down.
void PrinterStream::abort(const std::string & message, double now)
{
  outbox_.clear();
  clear_path();
  push("M104 S0");
  push("M140 S0");
  push("M410");
  // Where the head came to rest is not known here, so the lift is relative.
  // It also comes after a lift that was already sent: M410 may have cut that
  // one short.  Only the filament is not pulled back twice.
  const double up = std::min(settings_.hop, settings_.size_z - height_);
  if (homed_ && started_ && up > 0) {
    push("G91");
    push(format("G1 Z%.3f E%.5f F480", up, sent_lifted_ ? 0.0 : -settings_.retract), 0.3);
    push("G90");
  }
  lifted_ = true;
  if (homed_) {
    push(format("G0 X0 Y%.3f F%.0f", settings_.size_y - 5, settings_.travel_speed * 60), 1);
  }
  push("M85 S0");
  clear_at_ = now;
  enter(State::Ending, message, now);
}

// Changes of state, and the next moves.  Only called with an empty outbox.
void PrinterStream::decide(double now)
{
  switch (state_) {
    case State::Idle:
    case State::Fault:
      return;

    case State::Ending:
      if (!waiting_ && in_printer(now) <= 0) {
        enter(State::Idle, message_, now);
      }
      return;

    case State::Heating:
      // The bed first: it takes minutes, and a nozzle that waits for it hot
      // only cooks the plastic inside.
      if (!nozzle_on_) {
        if (bed_ >= settings_.bed - 1) {
          push(format("M104 S%.0f", settings_.nozzle));
          nozzle_on_ = true;
          message_ = "heating the nozzle";
        }
      } else if (nozzle_ < settings_.nozzle - 2) {
        hot_since_ = -1;
      } else if (hot_since_ < 0) {
        hot_since_ = now;
      } else if (now - hot_since_ >= 3) {
        enter(State::Ready, "waiting for points", now);
      }
      return;

    case State::Ready:
    case State::Holding:
      if (!path_.empty() && (finish_ || buffered_ >= settings_.lead)) {
        Point to = position_;
        if (!started_) {
          to = path_.front().to;
          started_ = true;
          path_.pop_front();
        }
        push_approach(to);
        enter(State::Printing, "", now);
      } else if (finish_) {
        end("finished", now);
      } else if (state_ == State::Ready && now - state_since_ > settings_.ready_timeout) {
        end("no points came", now);
      } else if (state_ == State::Holding && now - state_since_ > settings_.hold_timeout) {
        end("the points stopped coming", now);
      }
      return;

    case State::Printing:
      if (!path_.empty()) {
        if (in_printer(now) < settings_.ahead) {
          push_segment(path_.front());
          buffered_ = std::max(0.0, buffered_ - path_.front().duration);
          path_.pop_front();
        }
      } else if (finish_) {
        end("finished", now);
      } else if (in_printer(now) <= kLiftMargin) {
        // The last move is still running.  This lift follows it directly.
        push_lift();
        ++holds_;
        enter(State::Holding, "waiting for points", now);
      }
      return;
  }
}

// ── the line protocol ─────────────────────────────────────────────────────

void PrinterStream::transmit(const std::string & text, double now)
{
  link_.write(text);
  waiting_ = true;
  sent_at_ = heard_at_ = now;
}

bool PrinterStream::send_next(double now)
{
  if (replay_ >= 0) {
    for (const auto & entry : history_) {
      if (entry.first == replay_) {
        replay_ = replay_ + 1 < next_number_ ? replay_ + 1 : -1;
        transmit(entry.second, now);
        return true;
      }
    }
    fault("the printer asks for a line that is long gone", now);
    return false;
  }

  Line line;
  const bool active = state_ != State::Idle && state_ != State::Fault;
  if (active && state_ != State::Ending && next_number_ > 1 && now >= next_watchdog_) {
    line.text = format("M85 S%.0f", settings_.watchdog);
    next_watchdog_ = now + settings_.watchdog / 6;
  } else if (active && state_ != State::Ending && next_number_ > 1 && now >= next_poll_) {
    line.text = "M105";
    next_poll_ = now + 1;
  } else {
    if (outbox_.empty()) {
      decide(now);
    }
    if (outbox_.empty()) {
      return false;
    }
    line = outbox_.front();
    outbox_.pop_front();
  }

  if (starts_with(line.text, "M110")) {
    next_number_ = 0;
    history_.clear();
  }
  homing_sent_ = line.text == "G28";
  if (line.duration > 0) {
    sent_lifted_ = line.lifted;
  }
  std::string text = "N" + std::to_string(next_number_) + " " + line.text;
  unsigned checksum = 0;
  for (const char c : text) {
    checksum ^= static_cast<unsigned char>(c);
  }
  text += "*" + std::to_string(checksum);
  history_.emplace_back(next_number_++, text);
  if (history_.size() > kHistory) {
    history_.pop_front();
  }
  clear_at_ = std::max(clear_at_, now) + line.duration;
  repeats_ = 0;
  transmit(text, now);
  return true;
}

void PrinterStream::read_temperatures(const std::string & line)
{
  // "ok T:210.0 /210.0 B:60.0 /60.0 @:127 B@:0"
  const auto value = [&line](const char * name, double & out) {
      const size_t at = line.find(name);
      if (at != std::string::npos) {
        const char * text = line.c_str() + at + 3;
        char * rest = nullptr;
        const double parsed = std::strtod(text, &rest);
        if (rest != text && std::isfinite(parsed)) {
          out = parsed;
        }
      }
    };
  value(" T:", nozzle_);
  value(" B:", bed_);
}

void PrinterStream::handle(const std::string & line, double now)
{
  heard_at_ = now;
  if (line.find(" T:") != std::string::npos) {
    read_temperatures(line);
  }
  if (line.find("halted") != std::string::npos || line.find("KILL") != std::string::npos) {
    fault("the printer halted: " + line, now);
    return;
  }
  if (line == "start") {
    if (state_ != State::Idle) {
      fault("the printer restarted", now);
    }
    return;
  }
  if (line.find("cold extrusion") != std::string::npos) {
    if (state_ == State::Printing || state_ == State::Holding) {
      abort("the nozzle is too cold", now);
    }
    return;
  }
  if (starts_with(line, "Resend:")) {
    const long number = std::strtol(line.c_str() + 7, nullptr, 10);
    if (number >= 0 && number < next_number_) {
      replay_ = number;
      if (++repeats_ > kMaxRepeats) {
        fault("the connection to the printer is too noisy", now);
      }
    }
    // number == next_number_: it has everything, only an "ok" was lost.
    return;                                 // an "ok" follows
  }
  if (line == "ok" || starts_with(line, "ok ")) {
    waiting_ = false;
    if (homing_sent_ && replay_ < 0) {
      homed_ = true;
      homing_sent_ = false;
    }
  }
}

void PrinterStream::step(double now)
{
  std::string line;
  // Bounded: a printer that answers at once must not keep us here.
  for (int i = 0; i < 64; ++i) {
    while (link_.read(line)) {
      handle(line, now);
    }
    if (state_ == State::Fault) {
      return;
    }
    if (waiting_) {
      break;
    }
    if (!send_next(now)) {
      break;
    }
  }

  if (waiting_ && now - heard_at_ > kSilence) {
    // The line or its "ok" got lost.  Sending it again is harmless: Marlin
    // refuses a number it already had, and says so.
    if (++repeats_ > kMaxRepeats) {
      fault("the printer does not answer", now);
      return;
    }
    if (!history_.empty()) {
      transmit(history_.back().second, now);
    }
  }

  const bool printing = state_ == State::Printing || state_ == State::Holding;
  if (printing && nozzle_ < settings_.nozzle - 15) {
    abort("the nozzle is too cold", now);
  } else if (state_ != State::Idle && state_ != State::Ending &&
    (nozzle_ > settings_.nozzle + 20 || bed_ > settings_.bed + 40))
  {
    abort("the printer is too hot", now);
  }
}

}  // namespace printer
}  // namespace roc
