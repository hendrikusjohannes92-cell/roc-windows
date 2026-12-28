// printer_unit_test.cpp — "roc printer" without a graph: a live path against
// the simulated printer, in simulated time.
//
// The question behind most checks: does the hot nozzle ever rest on the part?

#include <cmath>
#include <cstdio>
#include <functional>
#include <limits>
#include <string>

#include "printer_sim.hpp"
#include "printer_stream.hpp"

using namespace roc::printer;

static int failures = 0;

#define CHECK(condition) \
  do { \
    if (!(condition)) { \
      std::fprintf(stderr, "FAILED  %s:%d  %s\n", __FILE__, __LINE__, #condition); \
      ++failures; \
    } \
  } while (0)

namespace
{

constexpr double kStep = 0.002;
constexpr double kPi = 3.14159265358979323846;

struct Bench
{
  explicit Bench(const SimulationOptions & options = {}, const Settings & settings = {})
  : machine(options), stream(machine, settings) {}

  void turn()
  {
    now += kStep;
    machine.advance(now);
    stream.step(now);
  }
  void run(double time)
  {
    for (const double end = now + time; now < end; ) {
      turn();
    }
  }
  bool until(State state, double limit)
  {
    for (const double end = now + limit; now < end; ) {
      if (stream.state() == state) {
        return true;
      }
      turn();
    }
    std::fprintf(
      stderr, "  still %s (%s) instead of %s\n", to_string(stream.state()),
      stream.message().c_str(), to_string(state));
    return false;
  }
  bool ready()
  {
    CHECK(stream.start(now).empty());
    return until(State::Ready, 60);
  }

  // A vase wall: a spiral, 30 mm/s, that rises 0.2 mm per turn.  Points
  // come 50 times a second, like the frames of a program somebody plays.
  Point vase(double t) const
  {
    const double angle = t * 30 / 15;
    return {60 + 15 * std::cos(angle), 60 + 15 * std::sin(angle),
      0.2 + 0.2 * angle / (2 * kPi), 0.08, 30};
  }
  void play(double time)
  {
    for (const double end = now + time; now < end; ) {
      if (now >= next_point) {
        const std::string reason = stream.add(vase(played));
        if (!reason.empty()) {
          std::fprintf(stderr, "  %s\n", reason.c_str());
          ++refused;
        }
        played += 0.02;
        next_point = std::max(next_point + 0.02, now);
      }
      turn();
    }
  }

  SimulatedMarlin machine;
  PrinterStream stream;
  double now = 100;
  double played = 0;
  double next_point = 0;
  int refused = 0;
};

void check_clean(const Bench & bench)
{
  CHECK(bench.machine.collisions() == 0);
  CHECK(bench.machine.outside() == 0);
  CHECK(bench.machine.cold() == 0);
  CHECK(bench.machine.nozzle_target() == 0);
  CHECK(bench.machine.bed_target() == 0);
  CHECK(!bench.machine.halted());
}

void test_whole_print()
{
  Bench bench;
  CHECK(bench.ready());
  bench.play(60);
  CHECK(bench.stream.state() == State::Printing);
  CHECK(bench.stream.finish(bench.now).empty());
  CHECK(!bench.stream.add(bench.vase(bench.played)).empty());
  CHECK(bench.until(State::Idle, 30));
  CHECK(bench.stream.message() == "finished");
  check_clean(bench);
  CHECK(bench.refused == 0);
  CHECK(bench.stream.holds() == 0);
  CHECK(bench.machine.longest_rest() < 0.05);
  // 60 s at 30 mm/s, give or take one point; all plastic but the last
  // retraction is in the part: 0.08 mm2 of line from 2.85 mm filament.
  const double printed = bench.machine.printed();
  CHECK(std::fabs(printed - 1800) < 5);
  const double filament = 0.08 * printed / (kPi * 2.85 * 2.85 / 4);
  CHECK(std::fabs(bench.machine.plastic() + 6.5 - filament) < 0.05);
  CHECK(bench.machine.z() > bench.machine.part_height() + 5);
}

// The points stop for a while, again and again, at every phase of the buffer.
void test_stalls()
{
  for (const double slowness : {1.0, 1.4}) {
    SimulationOptions options;
    options.slowness = slowness;
    Bench bench(options);
    CHECK(bench.ready());
    bench.play(5);
    for (int i = 0; i < 12; ++i) {
      bench.run(2.5 + 0.31 * i);
      bench.play(3 + 0.17 * i);
    }
    CHECK(bench.stream.finish(bench.now).empty());
    CHECK(bench.until(State::Idle, 60));
    check_clean(bench);
    CHECK(bench.stream.holds() >= 8);
    CHECK(bench.machine.longest_rest() < 0.3);
    std::fprintf(
      stderr, "  stalls, slowness %.1f: %zu holds, longest rest %.3f s\n", slowness,
      bench.stream.holds(), bench.machine.longest_rest());
  }
}

void test_points_never_return()
{
  Bench bench;
  CHECK(bench.ready());
  bench.play(5);
  CHECK(bench.until(State::Holding, 5));
  bench.run(1);
  CHECK(bench.machine.z() > bench.machine.part_height() + 1.5);
  CHECK(bench.until(State::Idle, 40));
  CHECK(bench.stream.message() == "the points stopped coming");
  check_clean(bench);
  CHECK(bench.machine.longest_rest() < 0.05);
  // And once more from the start.
  bench.played = 0;
  CHECK(bench.ready());
  bench.play(5);
  CHECK(bench.stream.finish(bench.now).empty());
  CHECK(bench.until(State::Idle, 30));
  check_clean(bench);
}

// A stop at any moment: heaters off at once, then up and away.
void test_stop()
{
  for (double moment = 0.05; moment < 24; moment += 0.73) {
    Bench bench;
    CHECK(bench.stream.start(bench.now).empty());
    const double begin = bench.now;
    while (bench.now < begin + moment) {
      bench.stream.state() == State::Ready || bench.stream.state() == State::Printing ?
      bench.play(0.02) : bench.turn();
    }
    CHECK(bench.stream.stop(bench.now).empty());
    // The one command that is under way comes first: homing takes 5 s.
    bench.run(moment < 6 ? 6 : 0.2);
    CHECK(bench.machine.nozzle_target() == 0);
    CHECK(bench.machine.bed_target() == 0);
    CHECK(bench.until(State::Idle, 10));
    check_clean(bench);
    // M410 itself keeps the nozzle where it is for a second.
    CHECK(bench.machine.longest_rest() < 1.3);
    if (bench.machine.printed() > 0) {
      CHECK(bench.machine.z() > bench.machine.part_height() + 1.5);
    }
  }
  // Also while a pause or an ordinary end is lifting the nozzle.
  for (double moment = 1.5; moment < 3.5; moment += 0.05) {
    Bench bench;
    CHECK(bench.ready());
    bench.play(4);
    bench.run(moment);
    if (bench.stream.stop(bench.now).empty()) {
      CHECK(bench.until(State::Idle, 10));
      check_clean(bench);
      CHECK(bench.machine.z() > bench.machine.part_height() + 1.5);
      CHECK(bench.machine.longest_rest() < 1.3);
    }
  }
}

void test_refusals()
{
  Bench bench;
  CHECK(!bench.stream.add({60, 60, 0.2, 0.08, 30}).empty());       // not started
  CHECK(!bench.stream.finish(bench.now).empty());
  CHECK(!bench.stream.stop(bench.now).empty());
  CHECK(bench.ready());
  CHECK(!bench.stream.start(bench.now).empty());
  const double nan = std::numeric_limits<double>::quiet_NaN();
  const double inf = std::numeric_limits<double>::infinity();
  const Point bad[] = {
    {nan, 60, 0.2, 0.08, 30}, {60, inf, 0.2, 0.08, 30}, {60, 60, nan, 0.08, 30},
    {60, 60, 0.2, nan, 30}, {60, 60, 0.2, 0.08, nan},
    {-1, 60, 0.2, 0.08, 30}, {121, 60, 0.2, 0.08, 30}, {60, -0.1, 0.2, 0.08, 30},
    {60, 60, 0, 0.08, 30}, {60, 60, 114, 0, 30},
    {60, 60, 0.2, 5, 30}, {60, 60, 0.2, -0.1, 30}, {60, 60, 0.2, 0.08, 0},
    {60, 60, 3, 0.08, 30},                                          // in the air
  };
  for (const Point & point : bad) {
    CHECK(!bench.stream.add(point).empty());
  }
  CHECK(bench.stream.accepted() == 0);
  CHECK(bench.stream.add({40, 40, 0.2, 0.08, 30}).empty());
  CHECK(bench.stream.add({80, 40, 0.2, 0.08, 30}).empty());
  CHECK(bench.stream.add({80, 80, 0.6, 0.08, 30}).empty());
  CHECK(!bench.stream.add({40, 80, 0.4, 0.08, 30}).empty());        // into the part
  // Across the gap that leaves, there is no plastic: 40 mm and 0.6 mm rise,
  // 40 mm along y, then a travel, then 20 mm.
  CHECK(bench.stream.add({40, 80, 0.6, 0.08, 30}).empty());
  CHECK(bench.stream.add({40, 60, 0.6, 0.08, 30}).empty());
  CHECK(bench.stream.finish(bench.now).empty());
  CHECK(bench.until(State::Idle, 30));
  CHECK(std::fabs(bench.machine.printed() - 100) < 0.1);
  check_clean(bench);

  // More than fits: refused, not swallowed and not printed late.
  Bench full;
  CHECK(full.ready());
  int refused = 0;
  for (int i = 0; i < 2000; ++i) {
    refused += full.stream.add(full.vase(i * 0.02)).empty() ? 0 : 1;
  }
  CHECK(refused > 900 && refused < 1100);
  CHECK(full.stream.buffered() <= 20);
}

// A thick, fast line is slowed down to what the hot end can melt.
void test_flow()
{
  Bench bench;
  CHECK(bench.ready());
  CHECK(bench.stream.add({20, 20, 0.3, 0.5, 60}).empty());
  CHECK(bench.stream.add({80, 20, 0.3, 0.5, 60}).empty());          // 3 mm3/s: 6 mm/s
  CHECK(std::fabs(bench.stream.buffered() - 10) < 1e-6);
}

// Lines that arrive damaged or not at all, answers that get lost.
void test_bad_connection()
{
  for (int kind = 0; kind < 3; ++kind) {
    SimulationOptions options;
    (kind == 0 ? options.damage_every : kind == 1 ? options.lose_every : options.lose_ok_every) =
      kind == 0 ? 17 : 400;
    Bench bench(options);
    CHECK(bench.ready());
    bench.play(40);
    CHECK(bench.stream.finish(bench.now).empty());
    CHECK(bench.until(State::Idle, 60));
    check_clean(bench);
    // Nothing is printed twice and nothing is left out.
    const double filament = 0.08 * bench.machine.printed() / (kPi * 2.85 * 2.85 / 4);
    CHECK(std::fabs(bench.machine.plastic() + 6.5 - filament) < 0.05);
    CHECK(bench.machine.printed() > 1100);
    std::fprintf(
      stderr, "  connection fault %d: longest rest %.2f s\n", kind, bench.machine.longest_rest());
  }
}

// The cable comes out, or this program dies: the printer switches off alone.
void test_watchdog()
{
  for (const bool printing : {false, true}) {
    Bench bench;
    CHECK(bench.stream.start(bench.now).empty());
    if (printing) {
      CHECK(bench.until(State::Ready, 60));
      bench.play(5);
    } else {
      bench.run(6.5);                                               // the bed is heating
      CHECK(bench.machine.bed_target() > 0);
    }
    bench.machine.cut = true;
    bench.run(38);
    CHECK(bench.stream.state() == State::Fault);
    CHECK(bench.machine.halted());
    CHECK(bench.machine.nozzle_target() == 0 && bench.machine.bed_target() == 0);
    CHECK(!bench.stream.start(bench.now).empty());
  }
  // And it stays quiet through a long wait with the heaters on.
  Bench bench;
  CHECK(bench.ready());
  bench.run(120);
  CHECK(!bench.machine.halted());
  CHECK(bench.until(State::Idle, 250));
  CHECK(bench.stream.message() == "no points came");
  check_clean(bench);
}

// The check behind the others: the simulated printer does notice a hot
// nozzle that rests on the part, and a move through it.
void test_simulation()
{
  SimulatedMarlin machine;
  double now = 0;
  for (const char * command : {"G28", "M83", "M109 S210", "G0 X10 Y10 Z0.4 F6000",
    "G1 X40 E1 F1800", "G0 Z0.2", "G0 X10", "M400"})
  {
    machine.write(command);
    for (const double end = now + 8; now < end; now += kStep) {
      machine.advance(now);
    }
  }
  CHECK(machine.longest_rest() > 6);
  CHECK(machine.collisions() == 2);
}

void test_settings()
{
  CHECK(check_settings({}).empty());
  const auto wrong = [](const std::function<void(Settings &)> & change) {
      Settings settings;
      change(settings);
      return !check_settings(settings).empty();
    };
  CHECK(wrong([](Settings & s) {s.nozzle = 261;}));
  CHECK(wrong([](Settings & s) {s.nozzle = std::numeric_limits<double>::quiet_NaN();}));
  CHECK(wrong([](Settings & s) {s.bed = 111;}));
  CHECK(wrong([](Settings & s) {s.lead = 0.1;}));
  CHECK(wrong([](Settings & s) {s.lead = 30;}));
  CHECK(wrong([](Settings & s) {s.watchdog = 0;}));
  CHECK(!wrong([](Settings & s) {s.nozzle = 260; s.bed = 107;}));
}

}  // namespace

int main()
{
  test_settings();
  test_simulation();
  test_whole_print();
  test_stalls();
  test_points_never_return();
  test_stop();
  test_refusals();
  test_flow();
  test_bad_connection();
  test_watchdog();
  if (failures != 0) {
    std::fprintf(stderr, "printer_unit_test: %d check(s) failed\n", failures);
    return 1;
  }
  std::fprintf(stderr, "printer_unit_test: ok\n");
  return 0;
}
