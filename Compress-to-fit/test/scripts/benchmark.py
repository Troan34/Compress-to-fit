import subprocess, os, sys, time, tempfile, statistics

ITERATIONS = 100
MAX_PRESET = 9

benchmark_file = sys.argv[1]
compressor = sys.argv[2]
comp_times = [[] for _ in range(MAX_PRESET + 1)]
decomp_times = []

preset = 0
for i in range(ITERATIONS):
    print(f"--- Iteration {i + 1}/{ITERATIONS} ---")

    with tempfile.TemporaryDirectory() as temp_dir:

        compressed = os.path.join(temp_dir, "compressed")
        restored = os.path.join(temp_dir, "restored")

        try:
            t_comp_start = time.perf_counter_ns()
            #compression (silenced unless it fails)
            subprocess.run([compressor, "-i", benchmark_file, "-o", compressed, "-preset", str(preset)],
                           check=True, capture_output=True, text=True)
            t_comp_end = time.perf_counter_ns()

            compressed += ".tzf"

            t_dec_start = time.perf_counter_ns()
            #decompression (silenced unless it fails)
            subprocess.run([compressor, "-i", compressed, "-o", restored],
                           check=True, capture_output=True, text=True)
            t_dec_end = time.perf_counter_ns()

            comp_times[preset].append((t_comp_end - t_comp_start) / 1000)
            decomp_times.append((t_dec_end - t_dec_start) / 1000)
            os.remove(compressed)
            os.remove(restored)

        except subprocess.CalledProcessError as e:
            #ctf return anything different from 0, print its stdout/stderr so CI shows the error
            print(f"\n[ERROR] Subprocess failed with exit code {e.returncode}")
            if e.stdout: print(f"--- Subprocess stdout ---\n{e.stdout}")
            if e.stderr: print(f"--- Subprocess stderr ---\n{e.stderr}")
            sys.exit(1)


    preset += 1
    preset %= MAX_PRESET + 1

print(f"All {ITERATIONS} iterations passed successfully.")

comp_means = []
comp_5percentile = []
comp_95percentile = []
comp_std_dev = []

decomp_means = []
decomp_5percentile = []
decomp_95percentile = []
decomp_std_dev = []
for i in range(MAX_PRESET + 1):
    comp_means.append(statistics.mean(comp_times[i]))
    comp_5percentile.append(statistics.quantiles(comp_times[i], n=100)[4])
    comp_95percentile.append(statistics.quantiles(comp_times[i], n=100)[94])
    comp_std_dev.append(statistics.stdev(comp_times[i]))

decomp_means.append(statistics.mean(decomp_times))
decomp_5percentile.append(statistics.quantiles(decomp_times, n=100)[4])
decomp_95percentile.append(statistics.quantiles(decomp_times, n=100)[94])
decomp_std_dev.append(statistics.stdev(decomp_times))


def print_table(title, means, p5, p95, std_dev, max_preset):
    print(title)
    header = f"{'Preset':>6} | {'Mean':>10} | {'5th':>10} | {'95th':>10} | {'std dev (σ)':>12}"
    print(header)
    print("-" * len(header))
    for i in range(max_preset + 1):
        print(
            f"{i:>6} | {means[i]:>10.2f} | {p5[i]:>10.2f} | {p95[i]:>10.2f} | {std_dev[i]:>12.2f}"
        )

print_table("Compression", comp_means, comp_5percentile, comp_95percentile, comp_std_dev, MAX_PRESET)
print()
print_table("Decompression", decomp_means, decomp_5percentile, decomp_95percentile, decomp_std_dev, 0)


