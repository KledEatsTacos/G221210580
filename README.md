# Multithreaded Producer–Consumer System with Deadlock Detection

Sakarya University – Operating Systems course project (Fall 2026–2027)

Producer and consumer threads pass data to each other through bounded buffers.
A separate detector thread watches the wait-for graph: it finds deadlocks,
reports them and recovers the system.

The code comments, program output and report are in Turkish. Some names you
will see: `uretici_tuketici` = producer–consumer, `deney` = experiment,
`ornek` = example, `sirali` = ordered.

## Build and run

You need Linux (or WSL), `gcc` and `make`.

```sh
make                                          # build
./uretici_tuketici configs/ornek.cfg          # example config from the assignment
./uretici_tuketici configs/deney3.cfg -v      # show every event in the terminal
```

| Option | Meaning |
|---|---|
| `-l file` | Log file (default: `calisma.log`) |
| `-c file` | Append the results to a CSV file |
| `-v` | Also print every event to the terminal |

`Ctrl+C` stops the program cleanly and still prints the summary.

## Tests and experiments

```sh
make test          # short correctness tests
make tsan          # race condition check with ThreadSanitizer
make deneyler      # all experiments, one after another (about 6 minutes)
make -j7 deneyler  # the same experiments, in parallel (about 1 minute)
```

Results are written to `results/`: `*.txt` is the terminal output, `*.log` is
the full log and `ozet.csv` is the summary table.

## Configuration file

```
A[22]      // size of buffer A
t:20       // run time (seconds)
P1>A       // P1 produces into A
A>C1       // C1 consumes from A
B>C3>A     // C3 consumes from B and produces into A
P1:2       // P1's interval (ms)
```

Optional lines added for the experiments:

| Line | Meaning |
|---|---|
| `mode:normal` | Default. A thread holds only one lock at a time |
| `mode:nested` | Relay threads nest two locks in the direction of the transfer (can deadlock) |
| `mode:ordered` | Two nested locks, taken in the same order by every thread (no lock deadlock) |
| `hold:2` | Wait after taking the first lock when locks are nested (ms) |
| `detect:100` | How often the detector checks (ms) |

A relay thread is a consumer that also produces, such as `C3` above.

## File layout

| File | Purpose |
|---|---|
| `src/main.c` | Startup, run time and shutdown |
| `src/config.c` | Configuration parser |
| `src/producer.c`, `src/consumer.c` | Producer and consumer threads |
| `src/worker.c` | Helpers shared by the threads |
| `src/buffer.c` | Bounded buffer |
| `src/sync.c` | Tracked mutex and condition variable operations |
| `src/monitor.c` | Table of which thread holds or waits for what |
| `src/deadlock.c` | Deadlock detection and recovery |
| `src/report.c` | Performance summary and correctness check |
| `src/common/` | Logging, time and error helpers |
| `configs/` | Example and experiment configurations |
| `tests/` | Test scripts and an independent log checker |
| `results/` | Outputs of the experiments and tests |
| `docs/REPORT.pdf` | Technical report (in Turkish) |
