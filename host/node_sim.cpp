// node-sim: the node's core (controller, record format, uplink, MQTT) run on Linux against the
// greenhouse model, publishing to a real MQTT broker. Simulated time runs as fast as the broker
// answers; outages and sensor faults are injected on the simulated clock.
//
//   node-sim --broker 127.0.0.1:1883 --device node01 --hours 2
//            [--boot 1] [--seed 1] [--epoch-ms 1798761600000]
//            [--outage START_S:SECONDS]... [--fault KIND:FROM_S:TO_S]

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <string>
#include <vector>

#include "gh/controller.hpp"
#include "gh/uplink.hpp"
#include "posix_transport.hpp"
#include "sim.hpp"

namespace {

// One reading a second. A 10-minute outage needs more than 600 slots: the node reconnects up
// to one backoff cap (32 s) after the network returns, and the buffer keeps filling meanwhile
// (docs/LOG.md). Experiment 2: 900 slots (49 KB) survive outages up to about 14.5 minutes,
// the 10-minute target with margin. --buffer picks another compiled size.
constexpr std::size_t kDefaultBuffer = 900;

struct Outage {
  uint32_t from_s, to_s;
};

struct Options {
  std::string host = "127.0.0.1", device = "node01";
  uint16_t port = 1883;
  double hours = 1;
  uint32_t boot = 1, seed = 1;
  long long epoch_ms = 1'798'761'600'000LL;  // 2027-01-01T00:00:00Z
  std::vector<Outage> outages;
  sim::Fault fault;
  double flaky_mean_s = 0;  // > 0: short random drops (1 to 5 s) about this often
};

sim::FaultKind parse_kind(const std::string& k) {
  if (k == "temp_stuck") return sim::FaultKind::TempStuck;
  if (k == "temp_dead") return sim::FaultKind::TempDead;
  if (k == "temp_spike") return sim::FaultKind::TempSpike;
  if (k == "temp_drift") return sim::FaultKind::TempDrift;
  if (k == "tank_leak") return sim::FaultKind::TankLeak;
  if (k == "level_dead") return sim::FaultKind::LevelDead;
  std::fprintf(stderr, "node-sim: unknown fault %s\n", k.c_str());
  std::exit(2);
}

}  // namespace

template <std::size_t N>
int run(const Options& o) {
  const std::string status = "gh/" + o.device + "/status", topic = "gh/" + o.device + "/r";
  PosixTransport net(o.host, o.port);
  gh::mqtt::Client client(net, {o.device.c_str(), status.c_str()});
  gh::Uplink<N> uplink(client, topic.c_str());
  gh::Controller controller;
  sim::Greenhouse greenhouse(o.seed);
  auto outages = o.outages;
  if (o.flaky_mean_s > 0) {  // a weak link: drops at random (exponential gaps), seeded
    std::mt19937 rng(o.seed + 1000);
    std::exponential_distribution<double> gap(1.0 / o.flaky_mean_s);
    std::uniform_int_distribution<uint32_t> len(1, 5);
    for (double at = gap(rng); at < o.hours * 3600; at += gap(rng)) {
      const auto from = static_cast<uint32_t>(at);
      outages.push_back({from, from + len(rng)});
    }
  }
  const auto& fault = o.fault;
  // Replay: simulated seconds from the end of the last outage until the backlog is empty.
  uint32_t last_outage_end = 0, replay_s = 0;
  for (const auto& out : outages) last_outage_end = std::max(last_outage_end, out.to_s);
  bool replayed = outages.empty() || o.flaky_mean_s > 0;

  bool fan = false, pump = false;
  const auto seconds = static_cast<uint32_t>(o.hours * 3600);
  uint32_t outage_s = 0;
  for (uint32_t t = 0; t < seconds; t++) {
    bool down = false;
    for (const auto& w : outages) down = down || (t >= w.from_s && t < w.to_s);
    net.down = down;
    outage_s += down;
    greenhouse.step(t, fan, pump, fault);
    const auto r = greenhouse.read(t, fault);
    const uint32_t now = t * 1'000u;
    const auto out = controller.step({r.temp_c, r.humidity_pct, r.tank_mm, r.light_raw, now});
    fan = out.fan;
    pump = out.pump;
    gh::Record rec;
    rec.boot = o.boot;
    rec.seq = t;
    rec.uptime_ms = now;
    rec.epoch_ms = o.epoch_ms + now;
    rec.temp_c = r.temp_c;
    rec.humidity_pct = r.humidity_pct;
    rec.tank_level_mm = r.tank_mm;
    rec.light_raw = r.light_raw;
    rec.state = static_cast<uint8_t>(out.state);
    rec.alarms = out.alarms;
    rec.fan = fan;
    rec.pump = pump;
    uplink.add(rec);
    // Ten polls per simulated second. Whenever an answer from the broker is due (a CONNACK, or a
    // PUBACK for the reading in flight), wait for it in real time: simulated time must not run
    // past network round trips, or every timeout would fire before any reply could arrive.
    for (uint32_t k = 0; k < 10; k++) {
      uplink.poll(now + k * 100);
      if (client.state() == gh::mqtt::Client::State::Connecting) {
        net.wait_readable(200);
      } else if (client.connected() && uplink.pending() > 0) {
        net.wait_readable(20);
      }
    }
    if (!replayed && t >= last_outage_end && uplink.pending() <= 1) {
      replayed = true;
      replay_s = t - last_outage_end;
    }
  }
  // Drain what is left (simulated time keeps running, the network is up).
  net.down = false;
  uint32_t now = seconds * 1'000u;
  for (int i = 0; i < 200'000 && uplink.pending() > 0; i++, now += 100) {
    uplink.poll(now);
    net.wait_readable(client.state() == gh::mqtt::Client::State::Connecting ? 200 : 20);
  }
  client.disconnect();
  std::printf("{\"readings\":%u,\"delivered\":%u,\"dropped\":%u,\"resent\":%u,\"pending\":%zu,"
              "\"connects\":%u,\"outage_s\":%u,\"fan_switches\":%u,\"pump_switches\":%u,"
              "\"buffer\":%zu,\"replay_s\":%d}\n",
              seconds, uplink.delivered(), uplink.dropped(), uplink.resent(), uplink.pending(), client.connects(),
              outage_s, controller.fan().switches(), controller.pump().switches(), N,
              replayed ? static_cast<int>(replay_s) : -1);
  return uplink.pending() == 0 ? 0 : 1;
}

int main(int argc, char** argv) {
  Options o;
  std::size_t buffer = kDefaultBuffer;
  for (int i = 1; i + 1 < argc; i += 2) {
    const std::string k = argv[i], v = argv[i + 1];
    if (k == "--broker") {
      o.host = v.substr(0, v.find(':'));
      o.port = static_cast<uint16_t>(std::stoi(v.substr(v.find(':') + 1)));
    } else if (k == "--device") {
      o.device = v;
    } else if (k == "--hours") {
      o.hours = std::stod(v);
    } else if (k == "--boot") {
      o.boot = static_cast<uint32_t>(std::stoul(v));
    } else if (k == "--seed") {
      o.seed = static_cast<uint32_t>(std::stoul(v));
    } else if (k == "--epoch-ms") {
      o.epoch_ms = std::stoll(v);
    } else if (k == "--outage") {
      const auto c = v.find(':');
      const auto from = static_cast<uint32_t>(std::stoul(v.substr(0, c)));
      o.outages.push_back({from, from + static_cast<uint32_t>(std::stoul(v.substr(c + 1)))});
    } else if (k == "--flaky") {
      o.flaky_mean_s = std::stod(v);
    } else if (k == "--buffer") {
      buffer = std::stoul(v);
    } else if (k == "--fault") {
      const auto a = v.find(':'), b = v.find(':', a + 1);
      o.fault = {parse_kind(v.substr(0, a)), static_cast<uint32_t>(std::stoul(v.substr(a + 1, b - a - 1))),
               static_cast<uint32_t>(std::stoul(v.substr(b + 1)))};
    } else {
      std::fprintf(stderr, "node-sim: unknown option %s\n", k.c_str());
      return 2;
    }
  }
  switch (buffer) {
    case 60: return run<60>(o);
    case 300: return run<300>(o);
    case 600: return run<600>(o);
    case 720: return run<720>(o);
    case 900: return run<900>(o);
    case 1200: return run<1200>(o);
    case 1800: return run<1800>(o);
    case 3600: return run<3600>(o);
    default:
      std::fprintf(stderr, "node-sim: --buffer must be 60, 300, 600, 720, 900, 1200, 1800 or 3600\n");
      return 2;
  }
}
