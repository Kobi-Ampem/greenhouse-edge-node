// Experiment 1: fan hysteresis band and minimum on/off time, against relay wear and heat.
// Seven simulated days per setting with the real controller and the greenhouse model.

#include <cstdio>

#include "../sim.hpp"
#include "gh/controller.hpp"

int main() {
  const float bands[] = {0.0f, 0.5f, 1.0f, 2.0f, 3.0f, 4.0f};
  const uint32_t min_times_s[] = {0, 30, 60, 180};
  std::printf("| band C | min on/off s | fan switches/day | minutes above 35 C/day | hottest C | fan on h/day |\n");
  std::printf("|---|---|---|---|---|---|\n");
  for (float band : bands) {
    for (uint32_t min_s : min_times_s) {
      gh::Settings s;
      s.fan_on_c = 30.0f;
      s.fan_off_c = 30.0f - band;
      s.fan_min_on_ms = s.fan_min_off_ms = min_s * 1'000;
      gh::Controller c(s);
      sim::Greenhouse g(42);
      bool fan = false, pump = false;
      double above35 = 0, hottest = 0, fan_s = 0;
      const uint32_t days = 7;
      for (uint32_t t = 0; t < days * 86'400; t++) {
        g.step(t, fan, pump, {});
        const auto r = g.read(t, {});
        const auto o = c.step({r.temp_c, r.humidity_pct, r.tank_mm, r.light_raw, t * 1'000u});
        fan = o.fan;
        pump = o.pump;
        above35 += g.truth().temp_c > 35.0;
        hottest = std::max(hottest, g.truth().temp_c);
        fan_s += fan;
      }
      std::printf("| %.1f | %u | %.1f | %.1f | %.2f | %.1f |\n", static_cast<double>(band), min_s,
                  c.fan().switches() / static_cast<double>(days), above35 / 60.0 / days, hottest, fan_s / 3600.0 / days);
    }
  }
}
