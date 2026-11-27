# TCP Congestion Control Visualization Using AIMD

**CNNP Project 44** — Visualization and experimentation of TCP congestion control using Additive Increase Multiplicative Decrease (AIMD).

## Description

TBD

## Requirements

- GCC (`gcc`) with `-Wall -Wextra -O2 -g`
- GNU Make (`make`)
- Additional runtime/visualization dependencies: TBD

## Build

```bash
make
```

To clean build artifacts:

```bash
make clean
```

## Run / Usage

```bash
make run-demo
```

Detailed usage: TBD

## Results

TBD

## Project Layout

```text
.
├── include/          # Header files
├── src/
│   ├── common/       # Shared utilities and protocol definitions
│   ├── sender/       # Sender implementation
│   └── receiver/     # Receiver implementation
├── scripts/          # Helper and automation scripts
├── viz/              # Visualization scripts
├── experiments/      # Experiment configurations and runners
├── results/
│   ├── raw/          # Raw CSV experiment outputs
│   └── figures/      # Generated plots and figures
├── tests/            # Unit and integration tests
├── docs/
│   ├── report/       # Project report
│   └── slides/       # Presentation slides
└── Makefile
```

## Team

- **Section:** 11
- **Team:** 6
- **Faculty:** Alekhya D

| Name | Roll Number |
| --- | --- |
| Bhargav | 2520090169 |
| Tarun | 2520090020 |
| V Rishi Pradyuman | 2520090131 |
