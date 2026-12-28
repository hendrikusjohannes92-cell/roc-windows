// printer_sim.hpp — a printer with Marlin that exists only in memory.
//
// It answers like Marlin 2.1.x on a serial line: numbered lines with a
// checksum, "ok" when a command is done, "Resend:" when a line is damaged, a
// planner that holds 15 moves, M109 and M190 that block, M410 that refuses
// moves for a second, M85 that halts it.  Behind that is just enough of a
// machine to see what a stream of moves would do to a part.
//
// Not simulated: acceleration (slowness stands in for it), oozing, the
// serial line's speed, and everything about how plastic sticks and cools.

#ifndef ROC_TOOL__PRINTER_SIM_HPP_
#define ROC_TOOL__PRINTER_SIM_HPP_

#include <cstddef>
#include <deque>
#include <string>

#include "printer_stream.hpp"

namespace roc
{
namespace printer
{

struct SimulationOptions
{
  double nozzle_rate = 40;        // degrees per second; a real one takes minutes
  double bed_rate = 20;
  double slowness = 1;            // moves take this many times as long as asked
  double latency = 0.002;         // s until a line has arrived
  double size_x = 120;
  double size_y = 120;
  double size_z = 115;
  // Faults, for the tests.  0: never.
  unsigned damage_every = 0;      // one character of every n-th line changes
  unsigned lose_every = 0;        // every n-th line never arrives
  unsigned lose_ok_every = 0;     // every n-th "ok" never arrives
};

class SimulatedMarlin : public Link
{
public:
  explicit SimulatedMarlin(const SimulationOptions & options = {});

  void write(const std::string & line) override;
  bool read(std::string & line) override;
  void advance(double now);       // lets the time pass until `now`

  // What the machine is doing.
  double x() const {return position_[0];}
  double y() const {return position_[1];}
  double z() const {return position_[2];}
  double nozzle() const {return nozzle_;}
  double nozzle_target() const {return nozzle_target_;}
  double bed_target() const {return bed_target_;}
  bool halted() const {return halted_;}

  // What it did to the part since it was homed.
  double printed() const {return printed_;}            // mm of line
  double plastic() const {return plastic_;}            // mm of filament, net
  double part_height() const {return top_ < 0 ? 0 : top_;}
  double longest_rest() const {return longest_rest_;}  // s hot, still, on the part
  size_t collisions() const {return collisions_;}      // moves through the part
  size_t outside() const {return outside_;}            // moves beyond the machine
  size_t cold() const {return cold_;}                  // extrusions while cold

  bool cut = false;               // the cable is out: nothing passes

private:
  struct Block
  {
    double to[3];
    double e = 0;
    double duration = 0;
  };

  void tick(double dt);
  void receive(const std::string & line);
  void execute();
  void move();
  void say(const std::string & line);
  void ok();
  void halt(const std::string & reason);
  bool number(char letter, double & value) const;

  SimulationOptions options_;
  double now_ = 0;
  bool running_ = false;
  std::deque<std::pair<double, std::string>> arriving_;
  std::deque<std::pair<double, std::string>> leaving_;
  std::deque<std::string> commands_;
  std::string current_;           // the command being executed, "" if none
  bool begun_ = false;
  double until_ = 0;              // the command blocks until then
  double busy_at_ = 0;
  long last_number_ = -1;
  unsigned lines_ = 0;
  unsigned oks_ = 0;

  std::deque<Block> planner_;
  double block_time_ = 0;         // into the first block
  double delay_ = 0;              // before the first block after a pause
  double from_[3] = {0, 0, 0};
  double position_[3] = {0, 0, 0};
  double planned_[3] = {0, 0, 0};
  double feed_ = 25;              // mm/s
  bool relative_ = false;
  bool relative_e_ = false;
  double planned_e_ = 0;

  double nozzle_ = 20;
  double bed_ = 20;
  double nozzle_target_ = 0;
  double bed_target_ = 0;
  double watchdog_ = 0;
  double moved_at_ = 0;
  bool halted_ = false;

  double top_ = -1;
  double printed_ = 0;
  double plastic_ = 0;
  double rest_ = 0;
  double longest_rest_ = 0;
  size_t collisions_ = 0;
  size_t outside_ = 0;
  size_t cold_ = 0;
};

}  // namespace printer
}  // namespace roc

#endif  // ROC_TOOL__PRINTER_SIM_HPP_
