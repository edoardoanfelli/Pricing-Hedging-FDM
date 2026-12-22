# FD Pricer: European and American options by Crank-Nicolson (C++ / Excel VBA)

Project for "Pricing vanilla options using a finite difference method" (P. Ferreira, V. Torri, M2 2026-2027).

* `include/fdpricer/`, `src/` : the C++ library (the engine)
* `api/` : flat C interface used by Excel (`libfdpricer_excel.dylib` on Mac, `fdpricer_excel.dll` on Windows)
* `tests/validation.cpp` : validation program (Black-Scholes comparison, convergence, American = European checks)
* `excel/FDPricer.bas` : VBA module (user interface)
* `results/` : output of the validation program (text + CSV for charts)
* `DESIGN.md` : every design choice and why, linked to the course material. **Read this before the presentation.**

## 1. Set up your Mac (once)

1. **Compiler.** Open the Terminal app and run `xcode-select --install`. This installs Apple's clang C++ compiler (no need for full Xcode).
2. **CMake** (the build tool). Easiest with Homebrew (https://brew.sh): `brew install cmake`. Without Homebrew, download the macOS .dmg from https://cmake.org/download/ and, in the CMake app, use *Tools > How to Install For Command Line Use*.
   Check: `clang++ --version` and `cmake --version` both print a version.
3. **VSCode extensions.** Open the `pricer` folder in VSCode (*File > Open Folder*). VSCode proposes the recommended extensions (C/C++ and CMake Tools): accept. If you are asked for a "kit", choose the one with `Clang` in its name.

## 2. Build and run the validation

In VSCode: *Terminal > Run Build Task* (Cmd+Shift+B) builds everything. Then *Terminal > Run Task > Run validation*.

Or in the VSCode terminal (*View > Terminal*), from the `pricer` folder:

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
mkdir -p results
./build/fdp_validation results
```

The last line must be `ALL CHECKS PASSED`. The CSV files in `results/` can be opened in Excel to make slides (Gamma with and without Rannacher, American put curves, exercise boundary).

You get three things in `build/`: `libfdpricer.a` (the engine), `libfdpricer_excel.dylib` (for Excel), `fdp_validation` (the test program).

**If Anaconda is installed** (the terminal prompt starts with `(base)`): conda exports `CC`, `CXX`, `CXXFLAGS` and `LDFLAGS`, and the dylib then links Anaconda's `libc++` (`@rpath/libc++.1.dylib`), which Excel cannot load. Build with a clean environment instead (this is what the VSCode build task does):

```bash
env -u CC -u CXX -u CFLAGS -u CXXFLAGS -u CPPFLAGS -u LDFLAGS cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"
env -u CC -u CXX -u CFLAGS -u CXXFLAGS -u CPPFLAGS -u LDFLAGS cmake --build build
otool -L build/libfdpricer_excel.dylib   # must show /usr/lib/libc++.1.dylib
```
If `build/` was first configured from a conda shell, delete it before rebuilding (`rm -rf build`).

## 3. Excel on Mac

Excel for Mac is **sandboxed**: it can only load a library from folders it is allowed to read, and the VBA `Declare` statement needs a literal absolute path.

1. Copy the library (asks for your Mac password):
   ```bash
   sudo mkdir -p "/Library/Application Support/Microsoft"
   sudo cp build/libfdpricer_excel.dylib "/Library/Application Support/Microsoft/"
   ```
   (Also available as the VSCode task "Install library for Excel".)
2. Open a new workbook. Show the Developer tab if needed (*Excel > Settings > Ribbon & Toolbar*, tick *Developer*). Open the Visual Basic editor (*Developer > Visual Basic*), then *File > Import File...* and choose `excel/FDPricer.bas`.
3. Run the macro `TestLibrary` (*Developer > Macros*). It must say `fdp_ping() = 42`.
4. Run the macro `BuildInterface`. It creates the sheets `Pricer` and `Curves`, the yellow input cells, the rate curve table, the **Price** button and the three charts.
5. Save as **Excel Macro-Enabled Workbook (.xlsm)**.

**If `TestLibrary` fails (error 53 "file not found"):**
* *To verify on your Mac:* some Excel versions only accept their own container. Copy the dylib to `~/Library/Containers/com.microsoft.Excel/Data/` and change the path in the 5 `Declare` lines of the `#If Mac` block to `/Users/<your user name>/Library/Containers/com.microsoft.Excel/Data/libfdpricer_excel.dylib` (Find/Replace in the VBA editor).
* Architecture: Excel on Apple Silicon is arm64, and your locally built dylib is too. If Excel runs under Rosetta, build a universal library: add `-DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"` to the first cmake command. Check with `lipo -info build/libfdpricer_excel.dylib`.
* A dylib that was downloaded (not built on your Mac) is quarantined: `xattr -d com.apple.quarantine libfdpricer_excel.dylib`.
* After rebuilding the library, quit Excel completely (Cmd+Q) before copying: Excel keeps the old one loaded.

## 4. Using the sheet

Yellow cells are inputs: Call/Put, European/American, maturity date, K, T0 (default `=TODAY()`), N, M, Smax as a multiple of K, S0, sigma, Rannacher steps, American method (Brennan-Schwartz or PSOR), and the rate curve (dates in column F, rates in column G, as many rows as you want; stop at the first empty row). Click **Price**.

Outputs: price, Delta, Gamma, Theta (per year), rho (parallel shift of the curve), vega, the Black-Scholes value with the average rate next to them, the effective Smax (Smax is adjusted so that S0 is a grid node), and the charts P(S), Delta(S), exercise boundary.

Suggested live demo (about 3 minutes):
1. European call: FD vs BS column, differences around 1e-4.
2. Switch to American call, same price (r >= 0), and the boundary chart says "no exercise boundary".
3. American put: early exercise premium = FD - BS, and the exercise boundary chart.
4. Put a negative rate curve: American put = European put, boundary disappears.
5. Set Rannacher steps to 0 with N = 25: Delta chart wiggles near K. Back to 2: smooth.

**Switching between slides and Excel during the talk:** in PowerPoint, *Slide Show > Set Up Slide Show > Browsed by an individual (window)* runs the show in a window, so Cmd+Tab goes to Excel and back without leaving the presentation. Keep Excel open on the `Pricer` sheet before you start.

## 5. Windows (optional)

Install Visual Studio 2022 (workload "Desktop development with C++") and CMake. Then:

```bat
cmake -S . -B build -A x64
cmake --build build --config Release
```

Copy `build\Release\fdpricer_excel.dll` to `C:\FDPricer\` (the path used in the `#Else` block of the VBA module). 64-bit Office only: 32-bit Office would need `__stdcall` exports.
