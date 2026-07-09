# FILE: scripts/analyze_threewire_root.py
#!/usr/bin/env python3
import argparse
import os
import re
from math import isnan

import ROOT

ROOT.gROOT.SetBatch(True)
ROOT.TH1.SetDefaultSumw2(False)

V_DIR_RE = re.compile(r"^V_(\d+)$")


def list_voltage_dirs(f):
    out = []
    for key in f.GetListOfKeys():
        name = key.GetName()
        m = V_DIR_RE.match(name)
        if not m:
            continue
        v = int(m.group(1))
        d = f.Get(name)
        if d and isinstance(d, ROOT.TDirectory):
            out.append((v, d))
    out.sort(key=lambda x: x[0])
    return out


def get_hist(d, name):
    obj = d.Get(name)
    if obj and isinstance(obj, ROOT.TH1):
        return obj
    return None


def get_first_event_hist(dV, base_name):
    evdir = dV.Get("events")
    if not evdir or not isinstance(evdir, ROOT.TDirectory):
        return None

    h0 = evdir.Get(f"{base_name}_evt_0000")
    if h0 and isinstance(h0, ROOT.TH1):
        return h0

    pat = re.compile(rf"^{re.escape(base_name)}_evt_\d+$")
    for key in evdir.GetListOfKeys():
        kname = key.GetName()
        if pat.match(kname):
            h = evdir.Get(kname)
            if h and isinstance(h, ROOT.TH1):
                return h
    return None


def make_canvas(name, title=""):
    c = ROOT.TCanvas(name, title, 1000, 700)
    c.SetGrid(1, 1)
    return c


def save_canvas_multi(c, outdir, base):
    os.makedirs(outdir, exist_ok=True)
    c.SaveAs(os.path.join(outdir, base + ".png"))
    c.SaveAs(os.path.join(outdir, base + ".pdf"))


def main():
    ap = argparse.ArgumentParser(description="Analyze three-wire Garfield++ ROOT scan output and produce summary ROOT + waveform plots.")
    ap.add_argument("input", help="Input ROOT file (single or merged)")
    ap.add_argument("-o", "--output", default=None, help="Output ROOT file (default: <input>_analysis.root)")
    ap.add_argument("--plot-dir", default=None, help="Directory to write PNG/PDF plots (default: <input>_plots/)")
    ap.add_argument("--pdf", default=None, help="Multipage PDF name for waveforms (default: <plot-dir>/pulse_waveforms.pdf)")
    ap.add_argument("--max-v-waveforms", type=int, default=9999, help="Max number of voltages to include in waveform PDF")
    args = ap.parse_args()

    inpath = args.input
    if not os.path.exists(inpath):
        raise SystemExit(f"Input file not found: {inpath}")

    outroot = args.output
    if outroot is None:
        base, _ = os.path.splitext(inpath)
        outroot = base + "_analysis.root"

    plot_dir = args.plot_dir
    if plot_dir is None:
        base, _ = os.path.splitext(inpath)
        plot_dir = base + "_plots"

    os.makedirs(plot_dir, exist_ok=True)
    pdf_path = args.pdf
    if pdf_path is None:
        pdf_path = os.path.join(plot_dir, "pulse_waveforms.pdf")

    fin = ROOT.TFile.Open(inpath, "READ")
    if not fin or fin.IsZombie():
        raise SystemExit(f"Failed to open input ROOT: {inpath}")

    volt_dirs = list_voltage_dirs(fin)

    fout = ROOT.TFile.Open(outroot, "RECREATE")
    if not fout or fout.IsZombie():
        raise SystemExit(f"Failed to create output ROOT: {outroot}")

    d_wave = fout.mkdir("waveforms")
    d_plots = fout.mkdir("plots")

    cpdf = make_canvas("c_wave", "Waveforms")

    if volt_dirs:
        cpdf.SaveAs(pdf_path + "(")

    for Vint, dV in volt_dirs[: args.max_v_waveforms]:
        dvout = d_wave.mkdir(f"V_{Vint:04d}")
        dvout.cd()

        # Raw current
        hIavg = get_hist(dV, "Iavg")
        hIevt = get_first_event_hist(dV, "I")

        # Shaped pulse (arb)
        hSavg = get_hist(dV, "Savg")
        hSevt = get_first_event_hist(dV, "S")

        def write_clone(h, newname=None):
            if not h:
                return None
            hc = h.Clone(newname if newname else h.GetName())
            hc.SetDirectory(dvout)
            hc.Write()
            return hc

        write_clone(hIavg, "Iavg")
        write_clone(hIevt, "I_evt_rep")
        write_clone(hSavg, "Savg")
        write_clone(hSevt, "S_evt_rep")

        # Plot: top raw current, bottom shaped pulse (if present)
        cpdf.Clear()
        cpdf.Divide(1, 2)

        cpdf.cd(1)
        if hIavg:
            hIavg.SetTitle(f"V={Vint} V : Iavg and one event;time [ns];I [A]")
            hIavg.Draw("hist")
            if hIevt:
                hIevt.SetLineColor(ROOT.kRed + 1)
                hIevt.Draw("hist same")
        elif hIevt:
            hIevt.SetTitle(f"V={Vint} V : I event;time [ns];I [A]")
            hIevt.Draw("hist")
        else:
            t = ROOT.TText(0.1, 0.5, f"V={Vint}: no I waveforms found")
            t.SetNDC(True)
            t.Draw()

        cpdf.cd(2)
        if hSavg:
            hSavg.SetTitle(f"V={Vint} V : Savg and one event (shaped);time [ns];arb")
            hSavg.Draw("hist")
            if hSevt:
                hSevt.SetLineColor(ROOT.kRed + 1)
                hSevt.Draw("hist same")
        elif hSevt:
            hSevt.SetTitle(f"V={Vint} V : S event (shaped);time [ns];arb")
            hSevt.Draw("hist")
        else:
            t = ROOT.TText(0.1, 0.5, f"V={Vint}: no shaped waveforms found")
            t.SetNDC(True)
            t.Draw()

        cpdf.SaveAs(pdf_path)
        save_canvas_multi(cpdf, plot_dir, f"waveforms_V{Vint:04d}")

    if volt_dirs:
        cpdf.SaveAs(pdf_path + ")")

    fout.Write()
    fout.Close()
    fin.Close()

    print(f"[done] Wrote analysis ROOT: {outroot}")
    print(f"[done] Wrote plots in: {plot_dir}")
    print(f"[done] Waveform multipage PDF: {pdf_path}")


if __name__ == "__main__":
    main()