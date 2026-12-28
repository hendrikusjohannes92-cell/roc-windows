// printer_stream.hpp — a path that arrives live, on its way to a 3D printer.
//
// Points come in while the printer is already printing, at the pace of
// whoever makes them.  PrinterStream keeps a short buffer of them, checks
// every one, and turns them into G-code for a printer that runs Marlin.
//
// The physical rule behind most of this file: a hot nozzle must not rest on
// the part.  It melts a hole or leaves a blob within a second or two.  So
// when points stop coming, the lift is queued behind the last move before
// the printer runs out of moves, and not after somebody noticed.
//
// No ROS, no serial port and no clock of its own: the time is a parameter
// and the printer is a Link.  That is what makes the stalls testable.

#ifndef ROC_TOOL__PRINTER_STREAM_HPP_
#define ROC_TOOL__PRINTER_STREAM_HPP_

#include <cstddef>
#include <deque>
#include <string>
#include <utility>

namespace roc
{
namespace printer
{

// Lines to and from a printer, without the line end.
class Link
{
public:
  virtual ~Link() = default;
  virtual void write(const std::string & line) = 0;
  virtual bool read(std::string & line) = 0;     // false: nothing there now
};

// Millimetres, seconds and degrees Celsius.  The defaults fit an Ultimaker 2
// Go: 120 x 120 x 115 mm, 2.85 mm filament, a PTFE coupler above the nozzle.
struct Settings
{
  double nozzle = 210;
  double bed = 60;

  double size_x = 120;
  double size_y = 120;
  double size_z = 115;
  double filament = 2.85;         // diameter
  double max_speed = 60;          // mm/s while extruding
  double travel_speed = 100;      // mm/s
  double max_flow = 3;            // mm3/s the hot end can melt; slows a move down
  double max_area = 1.0;          // mm2, cross-section of the thickest line
  double first_layer = 0.5;       // the first line lies at most this high
  double max_rise = 1.0;          // a line lies at most this far above the part

  double lead = 1.5;              // s of path in the buffer before it moves
  double ahead = 0.5;             // s of path inside the printer
  double max_buffer = 20;         // s of path in the buffer; more is refused
  double hold_timeout = 20;       // s without points until the print is ended
  double ready_timeout = 300;     // s hot and waiting for the first point
  double watchdog = 30;           // s until the printer itself switches off (M85)

  double hop = 2;                 // mm up when the path stops
  double retract = 6.5;           // mm of filament pulled back with it
  double retract_speed = 25;      // mm/s
};

// Never exceeded, whatever the settings ask for: PTFE degrades above 260.
constexpr double kNozzleCeiling = 260;
constexpr double kBedCeiling = 110;

// Empty if the settings can be used, otherwise what is wrong with them.
std::string check_settings(const Settings & settings);

struct Point
{
  double x = 0;
  double y = 0;
  double z = 0;
  double area = 0;                // mm2 of plastic along the way here; 0: travel
  double speed = 0;               // mm/s
};

enum class State
{
  Idle = 0,                       // heaters off
  Heating = 1,                    // homing, then the bed, then the nozzle
  Ready = 2,                      // hot, above the bed, waiting for points
  Printing = 3,
  Holding = 4,                    // ran out of points: lifted, waiting for more
  Ending = 5,                     // lifting, parking, heaters off
  Fault = 6                       // the printer halted or does not answer
};

const char * to_string(State state);

class PrinterStream
{
public:
  PrinterStream(Link & link, const Settings & settings);

  // Each returns an empty text, or why it was refused.
  std::string start(double now);
  std::string add(const Point & point);
  std::string finish(double now);           // print what is buffered, then end
  std::string stop(double now);             // drop everything, end now

  // Reads what the printer said and sends what is due.  Call it often.
  void step(double now);

  State state() const {return state_;}
  const std::string & message() const {return message_;}  // why it is in this state
  const Point & position() const {return position_;}      // last point sent
  double nozzle() const {return nozzle_;}
  double bed() const {return bed_;}
  double buffered() const {return buffered_;}             // seconds
  size_t accepted() const {return accepted_;}
  size_t rejected() const {return rejected_;}
  size_t holds() const {return holds_;}

private:
  struct Segment
  {
    Point to;
    double length = 0;
    double duration = 0;
  };
  struct Line
  {
    std::string text;
    double duration = 0;          // of the motion it causes
    bool lifted = false;          // whether the nozzle is up and retracted after it
  };

  void enter(State state, const std::string & message, double now);
  void fault(const std::string & message, double now);
  void push(const std::string & text, double duration = 0);
  void push_travel(double x, double y, double z);
  void push_lift();
  void push_approach(const Point & to);
  void push_segment(const Segment & segment);
  void end(const std::string & message, double now);
  void abort(const std::string & message, double now);
  void decide(double now);
  bool send_next(double now);
  void transmit(const std::string & text, double now);
  void handle(const std::string & line, double now);
  void read_temperatures(const std::string & line);
  void clear_path();
  std::string reject(const std::string & reason);
  double in_printer(double now) const {return clear_at_ > now ? clear_at_ - now : 0;}

  Link & link_;
  Settings settings_;

  State state_ = State::Idle;
  std::string message_;
  double state_since_ = 0;
  bool finish_ = false;
  bool homed_ = false;
  bool nozzle_on_ = false;
  double hot_since_ = -1;

  // The path.
  std::deque<Segment> path_;
  double buffered_ = 0;
  bool have_tail_ = false;
  Point tail_;                    // last point accepted
  bool gap_ = false;              // a point was refused since
  double top_ = -1;               // highest line accepted; -1: none yet
  bool started_ = false;          // the nozzle has been at the start of the path
  Point position_;
  double height_ = 0;             // of the nozzle, as last commanded
  bool lifted_ = false;           // up and retracted, once the outbox is sent
  bool sent_lifted_ = false;      // the same for what has been sent

  // The line protocol: one line at a time, numbered and with a checksum.
  std::deque<Line> outbox_;
  std::deque<std::pair<long, std::string>> history_;
  long next_number_ = 0;
  long replay_ = -1;              // next line to repeat, -1: none
  bool waiting_ = false;          // for an "ok"
  bool homing_sent_ = false;
  double sent_at_ = 0;
  double heard_at_ = 0;
  int repeats_ = 0;
  double clear_at_ = 0;           // when the printer runs out of moves
  double next_poll_ = 0;
  double next_watchdog_ = 0;

  double nozzle_ = 0;
  double bed_ = 0;
  size_t accepted_ = 0;
  size_t rejected_ = 0;
  size_t holds_ = 0;
};

}  // namespace printer
}  // namespace roc

#endif  // ROC_TOOL__PRINTER_STREAM_HPP_
