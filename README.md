# ComplexVisualizer

<p align="center">
  <strong>A High-Performance, Real-Time GPU Complex Function Visualizer built with C++17, OpenGL (GLSL) & Dear ImGui</strong>
</p>

<p align="center">
  <b>English</b> | <a href="README_ZH.md">简体中文</a>
</p>

<p align="center">
  <img src="images/meromorphic_poles.png" alt="Meromorphic function domain coloring showcase" width="85%" />
</p>

---

## Why ComplexVisualizer?

A complex function $f: \mathbb{C} \to \mathbb{C}$ maps a 2D plane onto another 2D plane—making its full graph a **2D surface embedded in 4D space**, which ordinary 2D curves or 3D heightmaps cannot convey intuitively.

**ComplexVisualizer** turns arbitrary complex expressions into interactive, per-pixel **Domain Coloring** and **Cartesian Grid** maps directly on the GPU. At a glance, you can visually inspect:

- **Zeros and Poles (and their multiplicity)**: Read the order and type of each zero or pole directly from the number and direction of rainbow phase cycles around it.
- **Essential Singularities**: Observe the dense, nested phase oscillations predicted by Picard's theorem (such as `exp(1/z)` near the origin).
- **Branch Points & Branch Cuts**: See principal-value discontinuities of multi-valued functions such as `log(z)`, `z^z`, and `atan(z)`.
- **Periodicity, Symmetry & Growth**: Explore conformal structure, real-axis periodicity, and hyperbolic growth interactively across the complex plane.

### Key Advantages

| Advantage | What It Brings |
| :--- | :--- |
| **True Per-Pixel GPU Acceleration** | Evaluates every pixel of the canvas in parallel on the GPU, delivering smooth panning and cursor-anchored zooming up to $10^6$ pixels/unit (over $6,600\times$ the initial scale). |
| **Runtime Formula-to-GLSL JIT Compilation** | Type any valid complex expression and watch it parse, translate to GLSL, and compile into a live GPU shader program in milliseconds—no restarts or manual shader coding. |
| **Complete Complex Math Grammar** | Supports unary signs (`-z`), imaginary unit `i`, constants `pi` / `e`, implicit multiplication (`2z`, `2exp(z)`), scientific notation, general complex powers (`z^w`), and 19 complex functions. |
| **Dual CPU/GPU Inspector & Atomic Updates** | Hover anywhere on the canvas to read 64-bit `std::complex<double>` values of $z$ and $f(z)$ in algebraic ($a+bi$) and polar ($r\angle\theta\pi$) forms (with full 17-digit tooltip details). New formulas activate atomically only after parsing and GPU linking succeed. |
| **Mixed-Precision FP64 & Low-Power Caching** | Automatically uses `GL_ARB_gpu_shader_fp64` when supported for sharper deep zooms, caches the rendered plot in an offscreen FBO texture when only the cursor moves, and idles cleanly via event-driven rendering. |
| **Built-in EN / 中文 Switching & Portability** | Unified single codebase with instant runtime bilingual UI and diagnostic switching, HiDPI-adaptive layout, and executable-relative shader loading for portable deployment. |

---

## Visual Gallery

All images below are rendered directly by **ComplexVisualizer**'s OpenGL 3.3 pipeline.

### 1. Essential Singularity — `exp(1/z)` *(Polar Mode + Modulus Contours)*
Visualizes the essential singularity at $z = 0$, where nested phase bands and modulus contours grow infinitely dense around the origin.

![exp(1/z)](images/exp_inv_z.png)

### 2. Meromorphic Rational Function — `(z^2 - 1)*(z - 2 - i)^2 / (z^2 + 2 + 2i)` *(Polar Mode + Modulus Contours)*
Demonstrates imaginary constants and unary negation: simple zeros at $z = \pm 1$, a double zero at $z = 2 + i$ (two full hue cycles), and two simple poles with reversed phase circulation.

![Meromorphic function](images/meromorphic_poles.png)

### 3. General Complex Power & Branch Cut — `z^z` *(Polar Mode + Modulus Contours)*
Evaluates full complex exponentiation $a^b = \exp(b \ln a)$, clearly exposing the principal branch cut along the negative real axis alongside flowing logarithmic spirals.

![z^z](images/z_pow_z.png)

### 4. Logarithmic Branch Points — `atan(z)` *(Polar Mode + Modulus Contours)*
Highlights the two branch points at $z = \pm i$, cleanly wrapped vertical branch cuts along the imaginary axis, and a simple zero at the origin.

![atan(z)](images/atan_branch_cut.png)

### 5. Cartesian Grid & Quadrant Mapping — `sin(z)` *(Cartesian Sine Wave + Blue Quadrant Indicator)*
Maps $\operatorname{Re}(f(z))$ to Red, $\operatorname{Im}(f(z))$ to Green, and encodes the four quadrants using distinct Blue channel levels—making horizontal periodicity and vertical hyperbolic growth immediately visible.

![sin(z) Cartesian mode](images/sin_z_cartesian.png)

---

## Supported Syntax & Controls

### Mathematical Grammar
- **Variable & Constants**: `z` (case-insensitive), imaginary unit `i`, `pi` ($\pi$), `e` ($e$)
- **Operators**: `+`, `-`, `*`, `/`, `^` (right-associative general complex power), unary `+` / `-`, implicit multiplication (`2z`, `3i`, `2(z+1)`, `2exp(z)`, `sin(z)cos(z)`), and scientific notation (`1e-3`, `2.5E+2`)
- **Built-in Functions (19)** *(case-insensitive, angles in radians)*:
  - **Trigonometric & Inverse**: `sin`, `cos`, `tan`, `asin`, `acos`, `atan`
  - **Hyperbolic**: `sinh`, `cosh`, `tanh`
  - **Exponential, Logarithms & Root**: `exp`, `log`, `ln`, `log10`, `sqrt` (`log` and `ln` both compute the principal natural logarithm)
  - **Complex Operations**: `abs`, `arg`, `conj`, `re`, `im`

### Interactive Controls
- **Pan**: Hold left-click and drag anywhere on the plot canvas.
- **Zoom**: Scroll the mouse wheel to zoom smoothly **anchored at the complex point under the cursor**, with adaptive 1-2-5 coordinate grid ticks.
- **Inspect**: Move the cursor over the canvas to read live $z$ and $f(z)$ values; hover over any reading in the sidebar to inspect full 17-digit double precision. The inspector retains the last sampled point when you return to the sidebar and re-evaluates it whenever the formula changes.
- **Render Modes**: Switch between **Polar (Domain Coloring)** with optional logarithmic modulus contours and **Cartesian (Sine Wave / Linear Modulo)** with optional four-level blue quadrant shading. Undefined or out-of-range regions are uniformly marked in dark gray.
- **Language Switch**: Click **中文 / EN** in the top bar of the sidebar to switch UI labels, About dialog, and error diagnostics instantly (auto-detects Chinese on Windows when a CJK system font is available).

---

## Technical Deep Dive

### 1. From Text Formula to GPU-Executable Code (AST & Dual-Target Emission)

An expression entered by the user—such as `-z^2 + exp(i*z)`—is just plain text. [`src/ComplexParser.cpp`](src/ComplexParser.cpp) implements a hand-written **recursive descent parser** that compiles it into a polymorphic **Abstract Syntax Tree (AST)** serving both CPU and GPU backends:

```mermaid
flowchart LR
    A["User Formula<br/>e.g. -z^2 + exp(i*z)"] --> B["Recursive Descent Parser<br/>(Precedence, Implicit Mul, Guards)"]
    B --> C["Candidate AST<br/>(Validated Before Commit)"]
    C --> D["CPU Path: AST::evaluate(z)<br/>std::complex&lt;double&gt;"]
    C --> E["GPU Path: AST::toGLSL()<br/>Nested GLSL Expression"]
    E --> F["Inject into complex.frag<br/>& OpenGL JIT Compile/Link"]
    F -->|Success| G["Atomic Swap of AST + Shader<br/>& GPU Render to FBO Cache"]
    D --> H["Precision Cursor Inspector"]
    G --> I["ImGui Composite (Plot + Axes + UI)"]
```

- **Strict Precedence & Lexing Disambiguation**: The grammar layers `Expression (+, -)` → `Term (*, /, implicit mul)` → `Unary (+, -)` → `Power (^, right-associative)` → `Factor (literals, constants, z, grouping, calls)`. Thus `-z^2` evaluates as `-(z^2)` and `2^-3` as `2^(-3)`. Lookahead on `e`/`E` cleanly distinguishes scientific notation (`1e-3`, `2e+3`) from implicit multiplication (`2e`, `2exp(z)`).
- **One AST, Two Backends**:
  - **CPU backend (`evaluate`)** traverses the tree with `std::complex<double>` to power the cursor inspector with 64-bit floating-point precision and explicit singularity checks.
  - **GPU backend (`toGLSL`)** emits a nested GLSL call tree matching the active numeric type (`Complex` / `NUM(...)`). For example, `-z^2 + exp(i*z)` translates to:
    ```glsl
    complex_add((-(complex_pow(z, Complex(NUM(2.0), NUM(0.0))))), complex_exp(complex_mul(Complex(NUM(0.0), NUM(1.0)), z)))
    ```
- **Atomic Commit & Structured Diagnostics**: Parsing builds into a separate candidate instance and the active AST + shader program swap together only after parsing, compilation, and linking all succeed. During incomplete edits, both canvas and inspector remain synchronized on the last valid formula while displaying column-accurate localized errors (`ParseErrorCode`).

---

### 2. Complex Math Library on the GPU (Analytic Continuation & Numerical Stability)

GLSL has no built-in complex number type. [`shaders/complex.frag`](shaders/complex.frag) represents each complex number $z = x + iy$ as a 2-component vector (`dvec2` when `GL_ARB_gpu_shader_fp64` is available, `vec2` otherwise) and implements elementary complex analysis directly on the GPU:

- **Scaled Division & Modulus**: Both `complex_div` and `magnitude` first scale by $m = \max(|x|, |y|)$ to prevent premature overflow/underflow of $x^2 + y^2$, while guarding exact division by zero.
- **Cancellation-Resistant Square Root**: `complex_sqrt` computes the larger component first via $\sqrt{(|z| + |x|)/2}$ and derives the smaller component from $y / (2t)$, avoiding catastrophic cancellation near the negative real axis.
- **Euler Extension & General Complex Powers**:
  - $\exp(x + iy) = e^x(\cos y + i\sin y)$
  - $\ln(z) = \ln|z| + i\arg(z)$ using scaled magnitude and axis-exact argument evaluation
  - $a^b = \exp(b \cdot \ln a)$ for arbitrary complex exponents (with direct multiplication fast-path for squaring)
  - $\sin(x + iy) = \sin x\cosh y + i\cos x\sinh y$, with $\sinh$, $\cosh$, and $\tanh$ derived cleanly via symmetry identities
- **Logarithmic Inverse Trigonometry & Pole Stabilization**:
  - $\arcsin(z) = -i\ln\!\left(iz + \sqrt{1 - z^2}\right)$ and $\arccos(z) = \frac{\pi}{2} - \arcsin(z)$ with principal-branch symmetry handling
  - $\arctan(z) = \frac{i}{2}\ln\!\left(\frac{i+z}{i-z}\right)$ with phase wrapping `mod(diff.y + PI, 2.0 * PI) - PI` for clean vertical branch cuts at $\pm i$
  - $\tan(z)$ switches smoothly to local Laurent expansion near poles and analytic asymptotes $\pm i$ for $|y| > 20$ (likewise $\tanh(z) \to \pm 1$ for $|x| > 20$), preventing `Inf / Inf = NaN` artifacts.

---

### 3. How the Graphics Hardware Pipeline Works Together

Evaluating a full-HD or 4K complex plane pixel by pixel on a CPU quickly bottlenecks to a few frames per second. Here is how CPU, driver, and GPU hardware cooperate in [`src/main.cpp`](src/main.cpp):

```mermaid
flowchart TD
    CPU["CPU (main.cpp)<br/>1. Parse Formula → GLSL Expression<br/>2. Inject into In-Memory complex.frag Template"]
    DRV["OpenGL Driver JIT Compiler<br/>glCompileShader + glLinkProgram<br/>→ Native GPU Machine Code (SASS / ISA)"]
    GEO["Static Geometry (Uploaded Once)<br/>VBO / VAO: 2 Full-Canvas Triangles (6 Vertices)"]
    UNI["Lightweight Uniform Upload<br/>View Center (High + Low), Zoom, Canvas Size, Color Flags"]
    RAST["GPU Rasterizer<br/>Expands 2 Triangles into Millions of Pixel Fragments<br/>Hardware-Interpolates TexCoords ∈ [0,1]²"]
    SM["GPU Shader Cores (SIMT Parallelism)<br/>Thousands of Threads Run complex.frag Simultaneously:<br/>Pixel → z → evaluate_fz(z) → HSL / RGB → FBO Texture"]
    COMP["Cached Composition & Event-Driven Present<br/>1. Reuse FBO Plot Texture When Only Cursor Moves<br/>2. Dear ImGui Overlays Sidebar, Cached Legends & Clipped Axes<br/>3. VSync Swap (glfwSwapBuffers) + Idle Event Sleep"]

    CPU --> DRV --> UNI
    GEO --> RAST
    UNI --> SM
    RAST --> SM --> COMP
```

1. **In-Memory Template & Driver JIT Compilation**: `complex.frag` is read once at startup and kept in RAM. Whenever you enter a valid formula, the placeholder slot is replaced and passed to `glCompileShader` / `glLinkProgram`, where the OpenGL driver compiles the GLSL directly into native GPU instructions for your graphics architecture.
2. **Minimal Geometry, Massive SIMT Parallelism**: For the plot canvas itself, only 6 vertices (two triangles spanning NDC `[-1, 1]²`) are uploaded to GPU memory. Redrawing the entire complex plane requires just **one draw call** (`glDrawArrays(GL_TRIANGLES, 0, 6)`) plus a handful of uniform values (including high/low split view center coordinates for extra precision). The GPU rasterizer spawns a fragment per physical pixel and dispatches thousands of shader threads simultaneously to compute $z \to f(z) \to \text{color}$.
3. **Offscreen FBO Plot Caching & Event-Driven Efficiency**: The rendered plot is stored in an offscreen framebuffer texture (`plotTexture`) and regenerated only when the formula, viewport, canvas size, or color settings change. Moving the cursor to inspect points reuses the cached GPU texture directly. Legend previews are likewise cached in OpenGL textures, VSync prevents tearing, and an idle window sleeps on `glfwWaitEvents()` until the next input event.
4. **Unified Single-Codebase Bilingual UI**: Main Chinese/English UI labels and error formatters are centralized in [`src/Localization.h`](src/Localization.h). ImGui `###` stable IDs prevent widget resets during language switches, while startup registers Simplified Chinese, ASCII, and mathematical symbol glyph ranges (`π ∠ · ± ∞ − ×`) once with automatic system font fallback so language switching requires no font reload.

---

## Building from Source

### Prerequisites
- C++17 compiler (MSVC, GCC, or Clang)
- CMake ≥ 3.20 (Ninja recommended)
- OpenGL 3.3 Core graphics driver
- Dependencies via **vcpkg** (or system packages): `glad`, `glfw3`, `imgui` (with `glfw-binding` and `opengl3-binding`; `imgui_stdlib` is included by default in vcpkg)

### Build Steps (Windows + MSVC + vcpkg)

Dynamic build (uses `x64-windows`):

```powershell
cmake -S . -B out/build/x64-Release -G Ninja `
  -DCMAKE_BUILD_TYPE=RelWithDebInfo `
  -DCMAKE_TOOLCHAIN_FILE=C:/vcpkg/scripts/buildsystems/vcpkg.cmake

cmake --build out/build/x64-Release
.\out\build\x64-Release\ComplexVisualizer.exe
```

Standalone single-file static build (uses `x64-windows-static`, embeds shaders & static CRT):

```powershell
cmake -S . -B out/build/x64-Static -G Ninja `
  -DCMAKE_BUILD_TYPE=Release `
  -DCOMPLEX_STATIC_RUNTIME=ON `
  -DVCPKG_TARGET_TRIPLET=x64-windows-static `
  -DCMAKE_TOOLCHAIN_FILE=C:/vcpkg/scripts/buildsystems/vcpkg.cmake

cmake --build out/build/x64-Static
```

Shaders are embedded into the executable automatically via [`cmake/embed_shaders.cmake`](cmake/embed_shaders.cmake) while still allowing an external `shaders/` folder next to the executable to override them during development.

---

## Project Structure

```text
ComplexVisualizer_v2/
├── cmake/
│   └── embed_shaders.cmake  # Generates embedded GLSL header at build time
├── images/                  # Rendered gallery screenshots
├── shaders/
│   ├── complex.vert         # Full-canvas clip-space vertex shader
│   └── complex.frag         # GPU complex math library & domain coloring template
├── src/
│   ├── ComplexParser.h      # AST interfaces, parser API & structured error codes
│   ├── ComplexParser.cpp    # Recursive descent parser, CPU evaluator & GLSL emitter
│   ├── Localization.h       # Unified EN/ZH string tables & diagnostic formatters
│   ├── ThirdPartyLicenses.h # Embedded third-party open-source license texts
│   └── main.cpp             # GLFW/OpenGL lifecycle, FBO plot cache, HiDPI UI & modals
├── CMakeLists.txt           # CMake build script with automatic shader & license sync
├── CMakeSettings.json       # Visual Studio CMake preset configuration
├── LICENSE                  # MIT License (TTT Lab)
└── THIRD_PARTY_LICENSES.txt # Third-party open-source notices (Dear ImGui, GLAD, GLFW)
```

## License

Licensed under the [MIT License](LICENSE) — Copyright © 2026 TTT Lab ([tttlab.com](https://tttlab.com)).  
Third-party open-source notices are included in [THIRD_PARTY_LICENSES.txt](THIRD_PARTY_LICENSES.txt).
