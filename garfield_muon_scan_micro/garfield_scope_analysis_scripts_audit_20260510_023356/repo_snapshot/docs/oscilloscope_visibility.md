# Oscilloscope Visibility

This document explains how `garfield_cosmic_scope_scan` turns a simulated detector current into a practical “would I see this on a scope?” decision.

The key point is that the repository does **not** define visibility purely from the existence of Garfield++ avalanche activity. Instead, it defines visibility through an explicit post-processing chain:

1. detector current waveform
2. termination-based voltage conversion
3. optional analog bandwidth shaping
4. optional additive noise
5. pulse metric extraction
6. threshold and SNR decision logic

That keeps the question tied to something experimentally meaningful.

---

## The operational question

The repository is built to answer:

> Given a wire, gas, voltage, track geometry, and scope model, does the resulting pulse become visible on an oscilloscope-like readout?

This means a pulse is not considered “visible” just because:

- TrackHeed made clusters
- avalanche electrons were produced
- an induced gas signal exists in principle

Instead, the pulse must also survive the chosen scope assumptions.

---

## Implemented waveform stages

The waveform model stored in the output files contains the following channels:

- `gas_induced_current_A`
- `direct_muon_image_current_A`
- `total_current_A`
- `raw_voltage_V`
- `shaped_voltage_V`
- `noisy_shaped_voltage_V`

These stages matter for visibility because the classification is performed only after the signal has been translated into a scope-facing voltage waveform.

---

## Stage 1: gas-induced current

### What it is

This is the Garfield sensor-induced current derived from:

- gas ionization
- electron transport
- avalanche multiplication
- optional ion transport

### What it is not

It is not yet a directly observable scope trace. It is a detector current-like quantity extracted from the Garfield sensor.

---

## Stage 2: optional direct muon image-current estimate

### Why it is present

The code keeps a conceptually separate prompt term for possible direct pickup-like current associated with the moving muon.

This exists because in some experimental situations one may want to compare:

- the gas-avalanche signal
- a direct prompt conductive/image-current estimate

### Important interpretation

This term is an explicit configurable estimate, not Garfield truth for the moving muon current itself.

### Role in visibility

The total current can therefore be:

\[
I_{\mathrm{total}}(t) = I_{\mathrm{gas}}(t) + I_{\mathrm{image}}(t)
\]

Visibility may change significantly depending on whether the direct prompt term is enabled and how large it is configured to be.

---

## Stage 3: current-to-voltage conversion

The first electronics model step is the simplest physically meaningful conversion:

\[
V_{\mathrm{raw}}(t) = I_{\mathrm{total}}(t)\,R_{\mathrm{term}}
\]

where:

- \(I_{\mathrm{total}}(t)\) is the total current
- \(R_{\mathrm{term}}\) is the configured termination, often 50 ohms

### Why this matters

An oscilloscope does not directly display current in the detector wire. It displays voltage across its input or termination environment. So visibility must be based on a voltage-domain quantity.

### Configurable parameter

- `termination_ohm`

---

## Stage 4: analog bandwidth shaping

The code can apply a one-pole low-pass filter to the raw voltage.

### Implemented model

The shaping is a single-pole low-pass approximation controlled by:

- `analog_bandwidth_Hz`
- `use_single_pole_lowpass`

This is intended to emulate finite frontend / oscilloscope bandwidth.

### Physical meaning

A real scope or frontend will not preserve infinitely fast structure. A narrow fast spike may:

- become lower in peak amplitude
- broaden in time
- become easier or harder to recognize depending on noise and bandwidth

### Why this matters for visibility

A pulse that looks large in the raw voltage may become less visible after bandwidth limitation, especially if the signal is extremely fast.

---

## Stage 5: additive noise

The repository can add deterministic Gaussian noise to the shaped waveform.

### Configurable parameter

- `noise_rms_V`

### Implementation behavior

The noise is added to the shaped waveform to produce:

- `noisy_shaped_voltage_V`

The noise generator is deterministic when the run seed is fixed, so repeated runs remain reproducible.

### Why this matters

A pulse is only experimentally useful if it stands above the relevant noise floor. Noise therefore enters directly into the visibility decision.

---

## Visibility classification channel

The repository supports classification using either:

- a shaped/noisy voltage waveform
- or the raw voltage waveform

### Default intent

The scope-facing decision is meant to be based on the scope model, i.e. on the waveform after shaping and optional noise behavior.

### Configurable choice

The classification behavior is controlled by:

- `classify_on_shaped_waveform`

When this is enabled, the visibility decision is tied to the shaped/noisy waveform pathway rather than to the ideal raw voltage.

### Practical meaning

This allows the user to distinguish between:

- **detector pulse exists**
- **scope would actually show it**

---

## Pulse metric extraction

Before making a visibility decision, the code computes waveform metrics from the selected voltage channel.

### Metrics extracted

For the relevant waveform, the code computes:

- peak value
- peak time
- trough value
- trough time
- absolute peak value
- baseline mean
- baseline RMS
- integral
- FWHM
- rise time
- fall time

### Why absolute peak is important

Signals can appear with either polarity depending on conventions and modeling details. The implementation therefore identifies the dominant excursion relative to baseline and uses the **absolute peak** for visibility testing.

This avoids incorrectly rejecting a physically real pulse simply because it is negative rather than positive.

---

## Baseline and noise interpretation

The code estimates a baseline from early waveform samples and computes:

- baseline mean
- baseline RMS

The explicit visibility noise value used in the classification summary is taken from the configured scope model:

- `noise_rms_V`

This is important because the classification is tied to the configured readout assumption, not only to the measured sample RMS in one particular waveform realization.

---

## Visibility criteria

A pulse is marked visible only if it passes both of the following:

### 1. Peak threshold

\[
|V_{\mathrm{peak}}| \ge V_{\mathrm{min}}
\]

where:

- \(V_{\mathrm{min}}\) is the configured minimum visible peak

Configurable parameter:

- `minimum_visible_peak_V`

### 2. SNR threshold

\[
\mathrm{SNR} = \frac{|V_{\mathrm{peak}}|}{\sigma_{\mathrm{noise}}}
\]

and visibility requires

\[
\mathrm{SNR} \ge \mathrm{SNR}_{\mathrm{min}}
\]

Configurable parameter:

- `minimum_visible_snr`

### Final rule

The pulse is marked visible only when both conditions are true.

This is recorded in the output as:

- `passes_peak_threshold`
- `passes_snr_threshold`
- `visible`

---

## Why two thresholds are used

A single threshold is usually not enough for practical observability.

### Peak threshold alone is insufficient

A pulse could exceed a tiny absolute threshold but still be buried in noise.

### SNR alone is insufficient

A pulse might technically have acceptable SNR if the assumed noise is tiny, but still be too small to be useful in real trigger, display, or analysis settings.

### Combined interpretation

Using both thresholds makes the visibility flag more experimentally meaningful.

---

## Meaning of `scope_snr`

In the manifest and run summary, the visibility SNR is reported as:

```text id="95qnnx"
scope_snr

This is the quantity used in classification.

Interpretation

large scope_snr means the pulse is large compared with the assumed RMS noise

small scope_snr means the pulse is likely difficult to distinguish from noise

Important note

This is a model-based SNR tied to the configured scope noise assumption. It is not a universal detector intrinsic property.

Meaning of visible

The field:

visible

means:

the pulse passed the configured visibility logic for the selected classification channel

It does not mean:

the pulse would be visible on every possible scope

the pulse is guaranteed to be visible in a real detector installation

the detector has no signal if visible = false

It means only:

under the chosen termination, bandwidth, noise, and threshold settings, the waveform passed the repository’s explicit scope-visibility rule

Raw peak vs shaped peak vs noisy shaped peak

The repository stores multiple peak quantities because each serves a different interpretation.

raw_peak_V

Peak after current-to-voltage conversion but before analog shaping.

Useful for:

understanding idealized electrical amplitude

checking the effect of termination alone

shaped_peak_V

Peak after bandwidth limitation but before added noise.

Useful for:

understanding analog frontend suppression/broadening

comparing bandwidth effects without stochastic noise

noisy_shaped_peak_V

Peak after shaping and noise addition.

Useful for:

realistic scope-trace interpretation

direct comparison to visibility classification when shaped/noisy classification is used

Pulse width and scope visibility

The repository also tracks pulse width through metrics like:

fwhm_ns

rise time

fall time

These are not directly part of the visibility decision, but they matter for interpretation.

Why width matters experimentally

Two pulses can have the same peak amplitude but very different usefulness:

one may be extremely narrow and bandwidth-suppressed

another may be wider and easier to observe or integrate

So pulse width plots are useful for determining not only if a pulse is visible, but how it becomes visible.

Bandwidth studies

One of the intended use cases of this repository is to answer questions like:

How much bandwidth do I need to preserve the pulse peak?

At what bandwidth does the signal become too smeared or too small?

Does a higher-gain operating point compensate for bandwidth loss?

How to study this

Run the same wire/gas/voltage point while varying:

analog_bandwidth_Hz

and compare:

shaped_peak_V

noisy_shaped_peak_V

scope_snr

visible

This is exactly the kind of question the scope model is meant to support.

Noise studies

Similarly, the repository supports explicit studies of required noise performance.

Useful question

Given a fixed gas/wire/voltage point:

how low must the effective RMS noise be to make the pulse visible?

How to study this

Scan or rerun while varying:

noise_rms_V

Then inspect:

scope_snr

visible

This directly answers the practical question:

what noise floor is required before this detector signal becomes experimentally usable?

Termination studies

The termination enters linearly in the raw voltage conversion:

Vraw=ItotalRterm
V
raw
	​

=I
total
	​

R
term
	​


So, all else fixed, increasing the effective termination increases the ideal raw amplitude.

Why this matters

Different readout environments may correspond to different effective impedance assumptions. Studying termination_ohm lets the user check whether the signal becomes visible only under a high-impedance assumption or remains visible even in a 50-ohm environment.

Important caution

This repository uses a simple direct conversion model. It does not claim to be a full transmission-line or frontend impedance network model.

Zero-voltage visibility

At zero voltage, the repository explicitly skips Garfield avalanche transport.

What visibility means there

If V = 0 and a pulse is still visible, that visibility must come from:

the configured direct image-current estimate

and the scope model applied to that estimate

So a visible zero-voltage result should not be interpreted as avalanche-based detector operation.

This is one reason the repository keeps:

gas-induced current

direct image-current estimate

total current

as separate channels.

What visibility does and does not prove
If a run is visible

That means:

under the configured scope model, the pulse exceeded both peak and SNR requirements

It suggests that the operating point is promising for experimental readout.

If a run is not visible

That means:

under the configured scope model, the pulse did not pass the visibility rule

It does not prove that:

no detector signal exists

a different scope model would fail

a different bandwidth, noise floor, or termination would also fail

So non-visibility is always conditional on the chosen electronics assumptions.

Practical experimental interpretation

A good way to use the visibility flag is:

First ask

Is Garfield producing primary ionization and avalanche gain at all?

Look at:

n_primary_electrons

n_avalanche_electrons

effective_gain

Then ask

Does the resulting voltage waveform survive the readout assumptions?

Look at:

raw_peak_V

shaped_peak_V

noisy_shaped_peak_V

scope_snr

visible

Then ask

What must change to make it visible?

Try varying:

voltage

gas

wire preset

bandwidth

noise RMS

termination

direct image-current estimate settings

Recommended visibility study workflow

A typical workflow is:

run a voltage scan for one wire and gas

inspect manifest.csv

plot:

scope peak vs voltage

scope SNR vs voltage

visibility vs voltage

waveform overlays

identify the approximate turn-on voltage for visibility

repeat for alternative gases or wires

repeat with different scope bandwidth and noise assumptions

This makes the visibility flag part of a larger operating-point study rather than a single yes/no answer.

Best practice when reporting results

When using outputs from this repository, it is best to report visibility in a fully qualified way.

Good phrasing

“Visible under 50-ohm termination, 500 MHz bandwidth, and 1 mV RMS noise”

“Not visible under the current scope model, but raw peak exceeds threshold before bandwidth limitation”

“Visibility depends strongly on whether the direct image-current estimate is included”

Less safe phrasing

“The detector is visible”

“The wire works”

“No signal exists”

The repository is designed to support precise conditional statements, not overly broad claims.

Summary

The oscilloscope-visibility model in this repository is deliberately simple, explicit, and useful.

It defines visibility through:

current-to-voltage conversion

optional low-pass shaping

optional noise addition

pulse metric extraction

peak and SNR thresholds

This lets the repository answer not just:

“Does Garfield produce signal?”

but the more experimental question:

“Under a concrete scope/electronics model, would I actually expect to see a pulse?”