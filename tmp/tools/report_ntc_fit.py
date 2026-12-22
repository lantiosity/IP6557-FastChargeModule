"""Reproduce the divider and apparent beta estimates from the bench captures."""
import csv
import json
from math import exp, log
from pathlib import Path
from statistics import mean

root = Path(__file__).resolve().parents[2] / "docs/firmware/bench_monitor_20261222"
ref = 298.15
fixed = 10000
betas = (3380, 3950)


def read(stem):
    return json.loads((root / "raw" / (stem + ".json")).read_text(encoding="utf-8"))


def convert(row):
    adc = mean(row["pa6"] + row["pa6_repeat"])
    r = fixed * (4095 / adc - 1)
    die = 25 + (1.43 - 1.20 * mean(row["die"]) / mean(row["vref"])) / 0.0043
    temps = [1 / (1 / ref + log(r / 10000) / b) - 273.15 for b in betas]
    return (row["local_time"], adc, r, die, *temps)


def fit(group):
    # Diagnostic only. Assumes equal temperatures at the die and the thermistor.
    xs = [1 / (row[3] + 273.15) - 1 / ref for row in group]
    ys = [log(row[2]) for row in group]
    x0, y0 = mean(xs), mean(ys)
    b = sum((x-x0)*(y-y0) for x, y in zip(xs, ys)) / sum((x-x0)**2 for x in xs)
    return b, exp(y0 - b*x0)


if __name__ == "__main__":
    if not (root / "raw/pa6_adc.json").is_file():
        raise SystemExit(f"Local PA6 captures required in {root / 'raw'}")
    rows = [convert(read(name)) for name in ("pa6_adc", "pa6_adc_repeat", "pa6_adc_current")]
    rows.extend(map(convert, read("pa6_cooling")))
    later = convert(read("pa6_later"))
    print("R25 if the initial bead was exactly 20 C:",
          [round(rows[0][2] * exp(-b*(1/293.15-1/ref))) for b in betas])
    with (root / "ntc.csv").open("w", newline="", encoding="utf-8") as out:
        writer = csv.writer(out)
        writer.writerow(("time", "adc", "ohm", "die_nom_C", "10k_B3380_C", "10k_B3950_C"))
        for row in rows + [later]:
            writer.writerow([row[0], *(round(x, 3) for x in row[1:])])
    for name, group in (("cold to peak", [rows[0], rows[3]]), ("all", rows), ("cooling", rows[3:])):
        print("%s: apparent B %.0f K, R25 %.0f ohm" % (name, *fit(group)))
    for end in (rows[3], rows[-1], later):
        # Remove a constant die offset by comparing rises from the first capture.
        dt = end[3] - rows[0][3]
        print("Rise die / 3380 / 3950:", *(round(end[i]-rows[0][i], 2) for i in (3,4,5)))
        cold = rows[0][5] + 273.15
        print("Apparent B with 10k cold anchor:", round(log(rows[0][2]/end[2])/(1/cold-1/(cold+dt))))
    for code in (2300, 2500, 3000):
        r = fixed * (4095 / code - 1)
        print(code, [round(1 / (1/ref + log(r/10000)/b) - 273.15, 2) for b in betas])
