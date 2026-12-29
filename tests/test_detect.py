import random

from ingest import detect


def noisy(n, mean=25.0, sd=0.2, seed=1):
    r = random.Random(seed)
    return [round(r.gauss(mean, sd), 1) for _ in range(n)]


def flags(det, xs):
    return [i for i, x in enumerate(xs) if det.update(x)]


def test_rules_catch_spikes_and_stuck_sensors():
    xs = noisy(200)
    xs[100] += 15
    assert 100 in flags(detect.Rules(max_step=3, stuck_n=50), xs)
    stuck = noisy(50) + [24.0] * 60
    assert flags(detect.Rules(max_step=3, stuck_n=50), stuck)[0] == 50 + 49


def test_quiet_data_raises_nothing():
    xs = noisy(5000)
    assert flags(detect.RollingZ(300, 6), xs) == []
    assert flags(detect.Ewma(0.01, 6), xs) == []
    assert flags(detect.Rules(3, 600), xs) == []


def test_z_and_ewma_catch_a_jump():
    xs = noisy(1000) + noisy(50, mean=30.0, seed=2)
    assert any(i >= 1000 for i in flags(detect.RollingZ(300, 6), xs))
    assert any(i >= 1000 for i in flags(detect.Ewma(0.01, 6), xs))


def test_failed_reads_are_skipped():
    d = detect.Ewma(0.1, 3, warmup=0)
    assert not d.update(None)
    assert not d.update(1.0)


def test_rate_catches_a_leak_not_a_level():
    level = [500.0] * 400 + [500.0 - 0.3 * i for i in range(300)]  # starts falling 0.3 mm/s
    hits = flags(detect.Rate(detect.Threshold(low=-12.0), 60), level)
    assert hits and hits[0] > 400
    assert flags(detect.Rate(detect.Threshold(low=-12.0), 60), [500.0] * 400 + [100.0] * 100) == list(range(400, 460))


def test_alerts_fire_once_per_episode():
    from ingest.record import Reading
    a = detect.Alerts(quiet_s=300)
    fired = []
    for seq in range(2000):
        temp = 24.0 if 500 <= seq < 1500 else 24.0 + (seq % 7) / 10  # stuck from 500 to 1499
        r = Reading("n", 1, seq, seq * 1000, 0, {"temp_c": temp, "humidity_pct": 60.0,
                    "tank_level_mm": 500.0, "light_raw": 0.0}, 0, 0, False, False, 0)
        fired += [(seq, t) for t in a.update(r)]
    assert [t for _, t in fired] == ["temperature sensor fault (jump or stuck)"]
    assert 790 <= fired[0][0] <= 800
