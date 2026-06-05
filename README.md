# Interactive Complex Function Visualizer

A high-performance, real-time interactive **Complex Function Visualization Engine** built with C++, OpenGL (GLSL), and Dear ImGui.

This project dynamically constructs an **Abstract Syntax Tree (AST)** by parsing mathematical expressions on the CPU, and compiles them Just-In-Time (JIT) into **GPU Fragment Shader code**. This enables per-pixel, highly parallelized **Domain Coloring** of complex algebra and transcendental functions directly on the graphics hardware.

---

## What It Does: Mathematical Aesthetics in Real-Time

This engine transforms abstract complex-valued functions $f(z)$ into intuitive, interactive visual maps. By mapping the properties of complex numbers (modulus and argument) to visual attributes (brightness and hue/color channels), it allows you to explore the geometric behavior of functions seamlessly.

![Domain Coloring Example 1](images/demo_polar.png) 
*Explore poles, zeros, and branch cuts in Polar Domain Coloring mode.*

![Cartesian Mapping Example](images/demo_cartesian.png)
*Visualize the real and imaginary components through Cartesian grid interference patterns.*

**Key Capabilities:**
* **Real-time Interaction:** Pan, zoom, and explore the complex plane at a buttery smooth 60+ FPS, completely unhindered by calculation bottlenecks.
* **Dynamic Expression Parsing:** Type any valid complex function (e.g., `exp(1/z)`, `sin(z^2) + ln(z)`) and see it rendered instantly.
* **Dual Rendering Modes:** Switch between classic Polar Domain Coloring (Hue = Argument, Brightness = Modulus) and Cartesian Projection (Red = Real, Green = Imaginary).

---

## Core Architecture: How It Works

The magic of this visualizer lies in its split-architecture approach, leveraging both the CPU for structural parsing and the GPU for heavy-lifting parallel computation.

### 1. CPU-Side: Recursive Descent Parsing & AST Construction
When a user inputs a string like `z^2 + sin(z)`, the C++ backend immediately processes it:
1. **Lexical & Syntax Analysis:** A custom-built recursive descent parser reads the string and enforces mathematical precedence rules.
2. **AST Generation:** The parser constructs an **Abstract Syntax Tree (AST)** in memory. For example, `z^2 + sin(z)` becomes a tree where the root is an addition operation, the left child is a power operation (`z`, `2`), and the right child is a function call (`sin`, `z`).
3. **Dual-Purpose Evaluation:** The AST nodes implement two crucial virtual methods:
   * `evaluate()`: Computes the precise value of the function at the cursor's location using `<complex>` for real-time probing.
   * `toGLSL()`: **(The JIT Compiler)** Recursively traverses the tree to emit equivalent GLSL code.

### 2. The JIT Bridge: Translating Math to Shaders
The engine intercepts the generated GLSL string from the AST and injects it into a pre-written Fragment Shader template. 

For instance, `z^2 + sin(z)` is translated into the GLSL equivalent:
```glsl
complex_add(complex_pow(z, 2.0), complex_sin(z))
```
The program then dynamically recompiles the shader and links it to the rendering pipeline on the fly.

---

## GPU Acceleration: Complex Arithmetic in GLSL

OpenGL and GLSL natively support floating-point vectors (`vec2`, `vec3`, `vec4`), but they **do not natively understand complex numbers**. 

To perform Domain Coloring, the complex plane is mapped to the screen's pixel grid. Each pixel represents a unique complex number $z = x + iy$. The GPU must compute $w = f(z) = u + iv$ for millions of pixels simultaneously. 

We engineered a **custom Complex Mathematical Library in GLSL** using `vec2` to represent $z$, where `z.x` is the real part and `z.y` is the imaginary part.

### Foundational Algebra
Basic arithmetic is translated into 2D vector math. For example, complex multiplication:
$(a + bi)(c + di) = (ac - bd) + (ad + bc)i$
```glsl
vec2 complex_mul(vec2 c1, vec2 c2) { 
    return vec2(c1.x * c2.x - c1.y * c2.y, c1.x * c2.y + c1.y * c2.x);
}
```

### Transcendental Functions via Euler's Formula
To compute complex exponentials and trigonometric functions, we rely heavily on Euler's formula: $e^{ix} = \cos(x) + i\sin(x)$.

**Complex Exponential ($e^z$):**
$e^{x+iy} = e^x \cdot e^{iy} = e^x(\cos(y) + i\sin(y))$
```glsl
vec2 complex_exp(vec2 c) {
    float ex = exp(c.x);
    return vec2(ex * cos(c.y), ex * sin(c.y));
}
```

**Complex Sine ($\sin(z)$):**
Using the exponential definition: $\sin(z) = \frac{e^{iz} - e^{-iz}}{2i}$
Which algebraically simplifies to: $\sin(x+iy) = \sin(x)\cosh(y) + i\cos(x)\sinh(y)$
```glsl
vec2 complex_sin(vec2 c) {
    return vec2(sin(c.x) * cosh(c.y), cos(c.x) * sinh(c.y));
}
```

### Domain Coloring: Mapping to Pixels
Once $w = f(z)$ is computed for a pixel, the result is mapped to colors:
1. **Hue (Color Type):** Derived from the argument (angle) of $w$. 
   $\theta = \text{atan2}(v, u)$. This maps directly to the HSL color wheel.
2. **Lightness (Brightness):** Derived from the modulus (magnitude) $|w| = \sqrt{u^2 + v^2}$. We use a non-linear scaling function to ensure both values near $0$ (dark) and approaching $\infty$ (bright) remain visible on a standard monitor.

Because the Fragment Shader processes thousands of pixels concurrently across the GPU's stream processors, the entire mathematical landscape is resolved in milliseconds, allowing for smooth zooming and panning through complex infinity.

---
*Created by Chenhao Yue.*