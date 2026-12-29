# Examples and tests

- Keep `examples/` focused on public API usage. Make each example readable on its own.
  Prefer `micula::App` for window lifetimes. Put related topics on separate pages.
- Put regression checks, simulated input and offscreen captures in `tests/`.
  Put timing and binary size measurements in `benchmarks/`. Keep temporary debugging tools outside tracked sources.
- Keep examples independent of tests and benchmarks in both directions, including source files,
  runtime assets, command-line modes and CMake targets. Verify builds with examples and tests enabled separately.
- Register platform-independent C++17 checks in the portable CTest group. Keep Windows backend
  dependencies out of that group. See [tests/README.md](tests/README.md).
