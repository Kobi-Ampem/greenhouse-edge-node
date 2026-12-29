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
#include <string>
#include <vector>

#include "gh/controller.hpp"
#include "gh/uplink.hpp"
#include "posix_transport.hpp"
#include "sim.hpp"

namespace {

// One reading a second. A 10-minute outage needs more than 600 slots: the node reconnects up
// to one backoff cap (32 s) after the network returns, and the buffer keeps filling meanwhile
// (docs/LOG.md). 12 minutes for now; experiment 2 sizes it against the ESP32's RAM.
constexpr std::size_t kBuffer = 720;

struct Outage {
  uint32_t from_s, to_s;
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

int main(int argc, char** argv) {
  std::string host = "127.0.0.1", device = "node01";
  uint16_t port = 1883;
  double hours = 1;
  uint32_t boot = 1, seed = 1;
  long long epoch_ms = 1'798'761'600'000LL;  // 2027-01-01T00:00:00Z
  std::vector<Outage> outages;
  sim::Fault fault;
  for (int i = 1; i + 1 < argc; i += 2) {
    const std::string k = argv[i], v = argv[i + 1];
    if (k == "--broker") {
      host = v.substr(0, v.find(':'));
      port = static_cast<uint16_t>(std::stoi(v.substr(v.find(':') + 1)));
    } else if (k == "--device") {
      device = v;
    } else if (k == "--hours") {
      hours = std::stod(v);
    } else if (k == "--boot") {
      boot = static_cast<uint32_t>(std::stoul(v));
    } else if (k == "--seed") {
      seed = static_cast<uint32_t>(std::stoul(v));
    } else if (k == "--epoch-ms") {
      epoch_ms = std::stoll(v);
    } else if (k == "--outage") {
      const auto c = v.find(':');
      const auto from = static_cast<uint32_t>(std::stoul(v.substr(0, c)));
      outages.push_back({from, from + static_cast<uint32_t>(std::stoul(v.substr(c + 1)))});
    } else if (k == "--fault") {
      const auto a = v.find(':'), b = v.find(':', a + 1);
      fault = {parse_kind(v.substr(0, a)), static_cast<uint32_t>(std::stoul(v.substr(a + 1, b - a - 1))),
               static_cast<uint32_t>(std::stoul(v.substr(b + 1)))};
    } else {
      std::fprintf(stderr, "node-sim: unknown option %s\n", k.c_str());
      return 2;
    }
  }
  const std::string status = "gh/" + device + "/status", topic = "gh/" + device + "/r";
  PosixTransport net(host, port);
  gh::mqtt::Client client(net, {device.c_str(), status.c_str()});
  gh::Uplink<kBuffer> uplink(client, topic.c_str());
  gh::Controller controller;
  sim::Greenhouse greenhouse(seed);

  bool fan = false, pump = false;
  const auto seconds = static_cast<uint32_t>(hours * 3600);
  uint32_t outage_s = 0;
  for (uint32_t t = 0; t < seconds; t++) {
    bool down = false;
    for (const auto& o : outages) down = down || (t >= o.from_s && t < o.to_s);
    net.down = down;
    outage_s += down;
    greenhouse.step(t, fan, pump, fault);
    const auto r = greenhouse.read(t, fault);
    const uint32_t now = t * 1'000u;
    const auto o = controller.step({r.temp_c, r.humidity_pct, r.tank_mm, r.light_raw, now});
    fan = o.fan;
    pump = o.pump;
    gh::Record rec;
    rec.boot = boot;
    rec.seq = t;
    rec.uptime_ms = now;
    rec.epoch_ms = epoch_ms + now;
    rec.temp_c = r.temp_c;
    rec.humidity_pct = r.humidity_pct;
    rec.tank_level_mm = r.tank_mm;
    rec.light_raw = r.light_raw;
    rec.state = static_cast<uint8_t>(o.state);
    rec.alarms = o.alarms;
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
              "\"connects\":%u,\"outage_s\":%u,\"fan_switches\":%u,\"pump_switches\":%u}\n",
              seconds, uplink.delivered(), uplink.dropped(), uplink.resent(), uplink.pending(), client.connects(),
              outage_s, controller.fan().switches(), controller.pump().switches());
  return uplink.pending() == 0 ? 0 : 1;
}
