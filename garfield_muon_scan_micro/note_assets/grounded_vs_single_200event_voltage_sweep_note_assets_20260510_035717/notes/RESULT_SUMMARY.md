# 200-event voltage sweep: grounded 0 V field wires vs single sense wire

## Configuration

- Gas: Ar/CO2 85/15
- Track: x-directed, centered at y = 0.20 cm, filtered to 1 cm length
- Event sample: first 200 complete filtered TrackHeed events from the 1000-event seed bank
- Geometries:
  - five_wire_basic_25um_carbon_sense, field wires at 0 V
  - single_wire_centered_25um_carbon_fiber
- Sense voltages: 800, 900, 1000, 1100, 1200 V
- Transport mode: macroscopic
- Scope threshold: peak >= 2 mV and SNR >= 5
- Waveform CSV output disabled; scalar peak/SNR summaries used

## Main result

The five-wire grounded-field geometry improves the median shaped peak voltage/SNR at every tested voltage.

| Sense voltage [V] | Ground visible fraction | Single visible fraction | Median peak ratio | Mean peak ratio |
|---:|---:|---:|---:|---:|
| 800 | 0.615 | 0.555 | 1.102 | 1.157 |
| 900 | 0.800 | 0.715 | 1.207 | 1.234 |
| 1000 | 0.880 | 0.850 | 1.210 | 1.242 |
| 1100 | 0.965 | 0.930 | 1.149 | 1.232 |
| 1200 | 0.985 | 0.970 | 1.258 | 1.328 |

Bootstrap median intervals stay above unity for all voltages:

| Sense voltage [V] | Median ratio | Bootstrap p16 | Bootstrap p84 |
|---:|---:|---:|---:|
| 800 | 1.1017 | 1.0829 | 1.1199 |
| 900 | 1.2067 | 1.1919 | 1.2196 |
| 1000 | 1.2101 | 1.1976 | 1.2304 |
| 1100 | 1.1494 | 1.1186 | 1.1648 |
| 1200 | 1.2582 | 1.2307 | 1.3022 |

## Interpretation

For this track position and gas configuration, nearby grounded field wires generally increase the event-level shaped peak/SNR relative to an isolated single sense wire. The effect is event-dependent but statistically robust in the paired 200-event sample.
