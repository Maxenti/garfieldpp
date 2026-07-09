
# generate_txt.py
lines = [
    "universe = vanilla\n",
    "executable = run_drift_chamber.sh\n",
    "output = logs/output_$(etaStart)_$(etaStop)_$(energy).out\n",
    "error = logs/error_$(etaStart)_$(etaStop)_$(energy).err\n",
    "log = logs/log_$(etaStart)_$(etaStop)_$(energy).log\n",
    "request_cpus = 4\n"
    "request_memory = 4 GB\n"
    "+JobFlavour = \"tomorrow\"\n",
    "queue etaStart, etaStop from (\n"
]

# Generate ranges
for start in range(0, eta_max, eta_step):
    stop = min(start + eta_step, eta_max)
    lines.append(f"{start} {stop}\n")

lines.append(")\n")

with open("scan_pT.txt", "w") as f:
    f.writelines(lines)

print("✅ scan_pT.txt generated.")