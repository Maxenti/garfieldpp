# garfield_cosmic_scope_scan

A production-minded Garfield++ analysis repository for answering a concrete detector-R&D question:

> Given a single cosmic muon passing near a single sense wire, for a chosen gas, wire geometry, voltage, and oscilloscope/electronics model, do I see a pulse, and what exactly is required to see it?

This repository is designed to be **physics-first**, **batch-scan friendly**, and **extendable**, while staying small enough to maintain cleanly on a typical lxplus / CERN-style environment.

It is intentionally more serious than a toy estimator. The intended workflow is:

1. define a gas, wire, geometry, track, and scope/electronics model
2. build a Garfield++ executable
3. run one simulation or a scan over many voltages / configurations
4. store machine-readable outputs and waveform files
5. produce summary plots
6. determine whether the simulated pulse would be visible on a scope under configurable assumptions

---

## Repository layout

```text
garfield_cosmic_scope_scan/
  CMakeLists.txt
  README.md

  include/
    types.hh
    presets.hh
    io.hh
    scope_model.hh
    sim_engine.hh

  src/
    presets.cc
    io.cc
    scope_model.cc
    sim_engine.cc
    garfield_cosmic_scope_scan.cc

  scripts/
    build.sh
    run_scan.sh
    plot_results.py

  docs/
    physics_model.md
    outputs.md
    oscilloscope_visibility.md
Physics scope

This repository models a single sense wire in a cylindrical outer grounded boundary intended to approximate a wire with approximately 5 cm of open gas around it on all sides.

The initial authoritative scope includes:

gases:

air defined in MediumMagboltz by composition

75% Ar / 25% CO2

wire presets:

25 µm carbon fiber

20 µm tungsten with 0.3 µm gold coating

7.7 µm carbon fiber with 0.3 µm nickel coating

voltage scans:

default 0 V to 3000 V

default 50 V step

cosmic-muon-like tracks:

configurable impact parameter

configurable angle

configurable track placement and timing window

detector/electronics outputs:

gas-induced current waveform

optional direct muon image-current estimate

total current waveform

raw detector voltage into termination

bandwidth-limited / scope-shaped waveform

pulse peak

pulse width / FWHM

scope SNR

visibility flag

ionization / avalanche outputs:

created ionization estimate

simulated clusters

simulated primary electrons

avalanche electrons / ions

effective gas gain

The code is structured so later extensions can replace the single-wire cylindrical approximation with richer geometries, field maps, frontend models, or alternative readout assumptions.

What is simulated vs what is derived

This repository keeps a strict distinction between Garfield++-simulated quantities and analytically / numerically derived post-processing quantities.

Examples of Garfield++-simulated quantities include:

gas transport

field-dependent drift and avalanche behavior

TrackHeed primary ionization generation

avalanche electron / ion counts

sensor-induced current waveform

Examples of derived or model-level quantities include:

current-to-voltage conversion into a termination impedance

bandwidth-limited scope shaping

noise injection model

scope SNR

visibility classification

optional direct muon image-current estimate when enabled

This distinction is preserved in naming, output fields, and documentation. The code does not claim Garfield++ simulated a quantity unless it actually did.

Key design principles

physics-first, not toy-first

no fake voltage dependence where Garfield++ transport should decide the behavior

TrackHeed startup handled carefully so the starting point is inside ionisable gas

sensor drift area set explicitly

gas signal and direct muon image-current contribution kept conceptually separate

deterministic directory layout and reproducible metadata-rich outputs

practical command-line execution for local or batch lxplus usage

modular code rather than one giant macro

Build requirements

The repository targets:

C++17

Garfield++

ROOT

CMake 3.16 or newer

Python 3 for plotting

Typical environments are:

lxplus with Garfield++ and ROOT already configured

local Linux/macOS environment with compatible ROOT and Garfield++ installation

Required software

a C++17 compiler

CMake

ROOT with CMake package support

Garfield++ headers and library

Python 3 with:

matplotlib

pandas

numpy

Build strategy

The top-level CMakeLists.txt supports two Garfield++ discovery modes:

preferred: a Garfield CMake package config is available

fallback: GARFIELD_HOME points to a Garfield installation and CMake discovers headers/libraries manually

ROOT is located via find_package(ROOT REQUIRED ...).

Example build
git clone <your-repo-url> garfield_cosmic_scope_scan
cd garfield_cosmic_scope_scan

mkdir -p build
cd build
cmake ..
cmake --build . -j
If Garfield is not found automatically
export GARFIELD_HOME=/path/to/Garfield
mkdir -p build
cd build
cmake ..
cmake --build . -j
Helper script

A convenience wrapper will also be provided:

./scripts/build.sh
Intended executable behavior

The main executable will be:

./build/garfield_cosmic_scope_scan

It is designed to support:

one-off runs for a specific wire / gas / voltage

voltage scans over one preset

full scans over wire preset × gas preset × voltage

configurable output root

configurable scope model

configurable timing / waveform window

configurable track impact parameter and angle

optional ion drift and optional direct muon image-current estimate

The exact CLI flags are defined in src/garfield_cosmic_scope_scan.cc and documented further in docs/outputs.md and docs/oscilloscope_visibility.md.

Output structure

The repository writes one output set per run in a deterministic layout:

<output_root>/<wire_name>/<gas_name>/voltage_XXXXV.json
<output_root>/<wire_name>/<gas_name>/voltage_XXXXV_summary.csv
<output_root>/<wire_name>/<gas_name>/voltage_XXXXV_waveform.csv

In addition, an output-root manifest is maintained:

<output_root>/manifest.csv

The manifest is intended to support fast scan-level aggregation and plotting.

Waveform files are designed to be simple to inspect, diff, archive, and post-process in Python.

Expected waveform components

Depending on enabled options, waveform outputs can include some or all of:

gas-induced current

direct muon image-current estimate

total current

raw voltage into termination

bandwidth-limited scope voltage

This makes it possible to compare:

what Garfield++ generated in the gas

what a terminated detector node would nominally produce

what an oscilloscope with finite bandwidth and noise would show

Visibility logic

The scope-visibility layer is designed to answer the actual instrumentation question, not only the detector-physics question.

At minimum, the repository will support a physically meaningful first-pass visibility model with:

direct current-to-voltage conversion through a configurable termination resistance

low-pass / bandwidth-limited shaping

configurable additive noise RMS

pulse metric extraction

threshold / SNR based visibility classification

Typical user-level questions it is meant to answer include:

does a pulse exceed a minimum peak threshold?

is the shaped peak above the noise by a required SNR?

how does visibility depend on gas, wire, and voltage?

is the pulse bandwidth-limited away by the assumed scope model?

More details are in docs/oscilloscope_visibility.md.

Important robustness features

This repository is explicitly being built to avoid common fragile behaviors in quick Garfield studies.

1. Safe TrackHeed startup

TrackHeed can fail or behave badly if a requested track start point is outside the ionisable medium.
The simulation engine therefore computes a safe in-gas track extent from:

outer cylinder radius

impact parameter

track angle / direction

and places the effective track segment accordingly.

2. Explicit sensor drift area

The simulation engine defines the drift area explicitly rather than assuming defaults. This is important for:

stable signal extraction

clear acceptance region definition

reproducible behavior across configurations

3. Voltage = 0 handling

The repository explicitly supports voltage scans that include 0 V.
This is useful for separating:

no-field / no-avalanche baseline behavior

field-driven transport onset

true gain turn-on behavior

4. Air vs Ar/CO2 handling

The gas layer is designed so that the gas definition is explicit, rather than hidden in ad hoc constants.
That matters especially for air, where transport and gain behavior differ strongly from typical chamber gases.

Typical workflow
Build
./scripts/build.sh
Run a scan
./scripts/run_scan.sh
Plot summaries and waveform overlays
python3 scripts/plot_results.py --input results

The exact options will be documented once the executable and plotting CLI are generated.

Planned outputs and plots

The plotting layer is intended to produce at least:

wire surface field vs voltage

effective gain vs voltage

raw peak voltage vs voltage

scope peak voltage vs voltage

scope SNR vs voltage

visibility vs voltage

pulse width vs voltage

created charge / created-pair estimates

waveform overlays at selected voltages

These are chosen to bridge detector physics and real instrumentation visibility.

Wire presets in this repository

The authoritative preset layer includes at least these wire definitions:

25um_carbon

20um_tungsten_0p3um_gold

7p7um_carbon_0p3um_nickel

The implementation tracks both nominal core material and coating metadata so outputs remain interpretable and reproducible.

Gas presets in this repository

The authoritative preset layer includes at least:

air

arco2_75_25

The implementation is expected to use MediumMagboltz composition definitions explicitly rather than opaque placeholders.

Reproducibility philosophy

The repository is intended to support reproducible scan campaigns.
To that end, outputs will include enough metadata to recover the full run context, including at least:

wire preset name

gas preset name

geometry settings

voltage

scope/electronics settings

timing / sampling settings

track parameters

simulation options

executable or configuration provenance where practical

This is especially important when comparing different gases, wires, and visibility assumptions.

What this repository is not claiming

This repository does not claim that the initial single-wire cylindrical model is a full realistic drift chamber cell or a full electronics chain. It is a deliberately limited but physically serious first analysis environment for answering a focused question about single-muon pulse visibility near one wire.

It does not automatically imply:

realistic neighboring field-wire effects

full chamber occupancy behavior

amplifier saturation

cable reflections

discriminator response

digitizer firmware response

full detector mechanical realism

Those can be layered on later. The code is being structured to allow that.

Documentation map

docs/physics_model.md

geometry assumptions

signal components

Garfield++ simulation path

what is simulated vs derived

docs/outputs.md

file naming

JSON/CSV contents

manifest layout

waveform column definitions

docs/oscilloscope_visibility.md

scope model

bandwidth and noise assumptions

pulse metrics

visibility classification logic

Development notes

This repository is meant to be:

clean enough to maintain

explicit enough to trust

simple enough to run on lxplus

structured enough to automate scans and offline plotting

The simulation core is intentionally isolated in sim_engine.hh/.cc, with output and scope logic separated into their own modules.

That separation makes it easier to:

test post-processing independently of Garfield transport

add richer frontend models later

adapt the same Garfield run to multiple visibility assumptions

extend the geometry model in a controlled way

Status

This repository is being generated recursively, one file at a time, with a fixed architecture and deterministic file list.

At this stage:

the top-level build system is in place

the remaining headers, source files, scripts, and docs will fill out the full analysis workflow

License and citation

Add the appropriate license and citation policy for your collaboration or R&D context before distributing results externally.

If you use this repository for detector R&D studies, keep the generated output metadata and documentation together with plots so later interpretation remains traceable.