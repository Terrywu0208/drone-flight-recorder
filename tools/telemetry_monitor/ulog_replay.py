#!/usr/bin/env python3
"""telemetry_monitor — ULog replay with the flight recorder's anomaly rules.

PLAN section 4.3: the same internal record model and the same two
anomaly ideas as the firmware health layer (firmware/core/health.c),
applied offline to real PX4 flight logs:

  STUCK  a watched value stays bit-identical for >= 5.0 s of log time.
         The firmware rule is "250 identical raw reads at 50 Hz";
         5.0 s is the same physical statement, rate-independent, so
         it transfers to logs sampled at any rate.
  GAP    a sample interval exceeds 5x the topic's median interval
         (with a 1 s absolute floor, so high-rate jitter never trips).

Watched streams, auto-picked per log: barometric pressure
(vehicle_air_data.baro_pressure_pa, else sensor_combined
.baro_alt_meter) and GPS position (vehicle_gps_position lat/lon).

Usage: ulog_replay.py <file.ulg> [--json] | --selftest
Requires: pyulog (pip install pyulog). Live PX4 SITL ingestion was
scoped out for this environment — see docs/measurements/m5-validation.md
for the feasibility note; the replay path is the validated one.
"""
import json
import statistics
import sys

STUCK_MIN_SECONDS = 5.0
GAP_FACTOR = 5.0
GAP_FLOOR_US = 1_000_000


def stuck_episodes(ts, values):
    """Runs of identical values spanning >= STUCK_MIN_SECONDS."""
    episodes = []
    run_start = 0
    for i in range(1, len(values) + 1):
        if i == len(values) or values[i] != values[run_start]:
            span_s = (ts[i - 1] - ts[run_start]) / 1e6
            if span_s >= STUCK_MIN_SECONDS and i - run_start > 1:
                episodes.append({"start_s": ts[run_start] / 1e6,
                                 "duration_s": round(span_s, 2),
                                 "samples": i - run_start,
                                 "value": values[run_start]})
            run_start = i
    return episodes


def gap_episodes(ts):
    if len(ts) < 3:
        return [], 0.0
    dts = [b - a for a, b in zip(ts, ts[1:])]
    median = statistics.median(dts)
    threshold = max(GAP_FACTOR * median, GAP_FLOOR_US)
    gaps = [{"start_s": ts[i] / 1e6, "duration_s": round(dt / 1e6, 2)}
            for i, dt in enumerate(dts) if dt > threshold]
    return gaps, median / 1e6


def analyse_stream(name, ts, values):
    gaps, median_period = gap_episodes(ts)
    return {"stream": name, "samples": len(ts),
            "median_period_s": round(median_period, 4),
            "stuck_episodes": stuck_episodes(ts, values),
            "gap_episodes": gaps}


def pick(ulog, topic, field):
    for d in ulog.data_list:
        if d.name == topic and field in d.data:
            return list(d.data["timestamp"]), list(d.data[field])
    return None, None


def analyse_ulog(path):
    from pyulog import ULog
    ulog = ULog(path)
    out = {"file": path,
           "duration_s": round((ulog.last_timestamp - ulog.start_timestamp) / 1e6, 1),
           "streams": []}
    ts, vals = pick(ulog, "vehicle_air_data", "baro_pressure_pa")
    label = "baro_pressure_pa"
    if ts is None:
        ts, vals = pick(ulog, "sensor_combined", "baro_alt_meter")
        label = "baro_alt_meter"
    if ts is not None:
        out["streams"].append(analyse_stream(label, ts, vals))
    ts, lat = pick(ulog, "vehicle_gps_position", "lat")
    if ts is not None:
        _, lon = pick(ulog, "vehicle_gps_position", "lon")
        out["streams"].append(analyse_stream("gps_lat", ts, lat))
        out["streams"].append(analyse_stream("gps_lon", ts, lon))
    return out


def selftest():
    ts = [i * 100_000 for i in range(200)]            # 10 Hz, 20 s
    vals = [1000.0 + (i % 7) for i in range(200)]
    for i in range(50, 130):
        vals[i] = 1013.25                              # 8 s stuck
    eps = stuck_episodes(ts, vals)
    assert len(eps) == 1 and eps[0]["duration_s"] >= 7.9, eps
    ts2 = [0, 100_000, 200_000, 5_200_000, 5_300_000]  # one 5 s gap
    gaps, _ = gap_episodes(ts2)
    assert len(gaps) == 1 and gaps[0]["duration_s"] == 5.0, gaps
    clean = stuck_episodes(ts, [float(i) for i in range(200)])
    assert clean == [], clean
    print("selftest OK: stuck + gap detected, clean series quiet")


def main():
    if "--selftest" in sys.argv:
        selftest()
        return
    if len(sys.argv) < 2:
        print(__doc__)
        return
    result = analyse_ulog(sys.argv[1])
    if "--json" in sys.argv:
        print(json.dumps(result, indent=1))
        return
    print(f"{result['file']}: duration {result['duration_s']} s")
    for s in result["streams"]:
        print(f"  {s['stream']}: {s['samples']} samples, median period "
              f"{s['median_period_s']} s, stuck={len(s['stuck_episodes'])}, "
              f"gaps={len(s['gap_episodes'])}")
        for e in s["stuck_episodes"]:
            print(f"    STUCK at {e['start_s']:.1f} s for {e['duration_s']} s "
                  f"({e['samples']} samples, value {e['value']})")
        for g in s["gap_episodes"]:
            print(f"    GAP at {g['start_s']:.1f} s for {g['duration_s']} s")


if __name__ == "__main__":
    main()
