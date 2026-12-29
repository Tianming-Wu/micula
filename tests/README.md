# Running tests

From the repository root on Windows or Linux, use a separate build directory.

```sh
cmake -S . -B build/tests -DMICULA_BUILD_EXAMPLES=OFF -DMICULA_BUILD_TESTS=ON
cmake --build build/tests --config Release --parallel 4
ctest --test-dir build/tests -C Release --output-on-failure
```

Linux builds the portable C++17 tests for translation, input and path parsing.
Add `-DMICULA_BUILD_GLB=ON` for the optional [CPU-only GLB reader](../modules/glb/README.md) test.
The Windows UI backend still requires the Windows SDK or MinGW-w64.
On Windows use `ctest --test-dir build/tests -C Release -L portable` for the same subset.
The full Windows suite uses desktop facilities including global hotkeys, fonts and graphics.
The viewport test requires MSVC and writes PNGs in the build directory.

For additional interactive checks on a Windows desktop, run `micula-color-picker-test --popup`,
`micula-local-drag-test --desktop` or `micula-viewport-test --smoke`.

## Benchmarks

Configure with `-DMICULA_BUILD_BENCHMARKS=ON` independently of tests and examples.
Use a Release build for `micula-chart-benchmark` and `micula-tree-benchmark`.
Compare the file sizes of `micula-icon-baseline`, `micula-icon-unused` and `micula-icon-used`.
With MSVC, `micula-viewport-benchmark --bench` measures window paints and `--offscreen`
measures backend rendering with guides. These measurements exclude the example's knot shader.
