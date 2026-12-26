# ComplexVisualizer（复变函数可视化计算器）

<p align="center">
  <strong>基于 C++17、OpenGL (GLSL) 与 Dear ImGui 构建的高性能 GPU 实时复变函数可视化引擎</strong>
</p>

<p align="center">
  <a href="README.md">English</a> | <b>简体中文</b>
</p>

<p align="center">
  <img src="images/meromorphic_poles.png" alt="亚纯复变函数域着色效果展示" width="85%" />
</p>

---

## 为什么需要它？它能带来什么？

实变函数 $y = f(x)$ 可以在平面直角坐标系中画成一条曲线，但复变函数 $f: \mathbb{C} \to \mathbb{C}$ 将二维复平面映射到另一个二维复平面，其完整图像本质上是 **嵌入四维空间的二维曲面**，传统二维曲线或三维曲面很难直观呈现全貌。

**ComplexVisualizer** 在显卡上实时执行 **极坐标域着色（Domain Coloring）** 与 **直角坐标网格着色**，将抽象的复分析公式直接转化为可自由漫游的高清彩色复平面图像。你无需手算繁琐解析式，**一眼就能直观“看见”**：

- **零点与极点（及其阶数）**：通过某一点周围彩虹色环的绕转周数与方向，直接判断零点/极点的位置与重数；
- **本质奇点（Essential Singularity）**：直观看到皮卡定理预言的无限高频相位震荡与嵌套色带（如原点附近的 `exp(1/z)`）；
- **分支点与分支切割线（Branch Points & Branch Cuts）**：清晰观察 `log(z)`、`z^z`、`atan(z)` 等多值函数的主值相位断层；
- **周期性、共形对称性与增长规律**：适用于复变函数学习、课堂演示、数学可视化探索与创意绘图。

### 核心优势

| 核心优势 | 带来的实际体验 |
| :--- | :--- |
| **真·GPU 逐像素并行加速** | 在显卡上同时并行解算整幅画布的百万级像素，告别 CPU 逐像素卡顿，支持丝滑拖拽与**以鼠标指针为中心**的平滑缩放（最高达 $10^6$ 像素/单位，超初始比例 6,600 倍）。 |
| **运行时公式 JIT 热编译** | 输入任意合法复数公式，毫秒级动态解析、翻译为 GLSL 并热编译为显卡着色器程序，所输即所得，无需重启软件或手写 Shader。 |
| **完整复数代数与超越语法** | 原生支持一元正负号（`-z`）、虚数单位 `i`、常数 `pi`/`e`、隐式乘法（`2z`、`2exp(z)`）、科学计数法、一般复数幂 `z^w` 及 19 个复变函数。 |
| **高精度双工探测与原子切换** | 鼠标悬停画布任意点，实时以 64 位双精度读取 $z$ 与 $f(z)$ 的代数形式（$a+bi$）和极坐标形式（$r\angle\theta\pi$），悬停读数可展开 17 位有效数字；新公式在解析与着色器链接全部成功后才原子切换，绝不同步错乱。 |
| **混合精度 FP64 与低功耗缓存** | 自动检测并启用显卡 `GL_ARB_gpu_shader_fp64` 扩展增强深缩放精度；画布结果缓存在离屏 FBO 纹理中，仅移动探针时不重复渲染全屏着色器，空闲时事件驱动休眠零空转。 |
| **单工程内置中英切换与便携部署** | 单份代码内置中英双语实时切换与高 DPI 自适应界面，着色器按可执行文件相对路径加载，输出目录拷走即可直接运行。 |

---

## 经典复变函数视觉画廊

以下全部插图均由 **ComplexVisualizer** 的 OpenGL 3.3 渲染管线直接输出。

### 1. 本质奇点 — `exp(1/z)` *（极坐标模式 + 对数模等高线）*
展现原点 $z = 0$ 处的本质奇点：靠近原点时色相与对数模等高线无限加密，直观呈现皮卡定理的视觉魅力。

![exp(1/z)](images/exp_inv_z.png)

### 2. 亚纯有理函数 — `(z^2 - 1)*(z - 2 - i)^2 / (z^2 + 2 + 2i)` *（极坐标模式 + 对数模等高线）*
展示完整复数语法（虚数单位 `i` 与负号）：可见 $z = \pm 1$ 两个一阶零点、右上角 $z = 2 + i$ 的二阶零点（色环绕转两周），以及上下两个相位反向绕转的一阶极点。

![亚纯有理函数](images/meromorphic_poles.png)

### 3. 一般复数幂与分支切割 — `z^z` *（极坐标模式 + 对数模等高线）*
基于完整复数幂 $a^b = \exp(b \ln a)$ 计算，清晰呈现负实轴上的主值对数分支切割线以及右半平面舒展的螺旋等高线。

![z^z](images/z_pow_z.png)

### 4. 对数分支点 — `atan(z)` *（极坐标模式 + 对数模等高线）*
突出显示虚轴上 $z = \pm i$ 两个分支点、经过周期收拢的竖直分支切割线，以及原点零点的同心波纹。

![atan(z)](images/atan_branch_cut.png)

### 5. 直角坐标网格与象限着色 — `sin(z)` *（直角坐标正弦波 + 蓝色象限指示）*
将实部 $\operatorname{Re}(f(z))$ 映射为红色、虚部 $\operatorname{Im}(f(z))$ 映射为绿色，并用四级蓝色亮度区分四个象限，横向周期震荡与纵向双曲增长一目了然。

![sin(z) 直角坐标模式](images/sin_z_cartesian.png)

---

## 支持的语法与交互操作

### 数学表达式语法
- **变量与常量**：自变量 `z`（不区分大小写）、虚数单位 `i`、圆周率 `pi`（$\pi$）、自然常数 `e`（$e$）
- **运算符**：`+`、`-`、`*`、`/`、`^`（右结合一般复数幂）、一元正负号 `+`/`-`、隐式乘法（如 `2z`、`3i`、`2(z+1)`、`2exp(z)`、`sin(z)cos(z)`）、科学计数法（如 `1e-3`、`2.5E+2`）
- **内置函数（共 19 个）** *（不区分大小写，角度以弧度计）*：
  - **三角与反三角**：`sin`、`cos`、`tan`、`asin`、`acos`、`atan`
  - **双曲函数**：`sinh`、`cosh`、`tanh`
  - **指数、对数与平方根**：`exp`、`log`、`ln`、`log10`、`sqrt`（`log` 与 `ln` 均为自然对数主值）
  - **复数辅助运算**：`abs`（模）、`arg`（辐角）、`conj`（共轭）、`re`（实部）、`im`（虚部）

### 交互方式
- **平移画布**：在右侧复平面按住鼠标左键拖拽。
- **缩放视口**：滚动鼠标滚轮，**以当前指针所在的复数点为锚点**缩放，背景网格按 1-2-5 序列自适应切换刻度。
- **数值探测**：鼠标移到画布上即可查看实时 $z$ 与 $f(z)$，将鼠标悬停在侧栏数值上可查看完整 17 位有效数字；移回侧栏时探针会保留最后采样点，切换公式时自动在该点重新求值。
- **模式与图例**：支持极坐标（可选对数模等高线）与直角坐标（正弦波 / 线性折叠，可选蓝色象限指示）两种模式，未定义或超出计算范围的区域统一以深灰色标识。
- **双语热切换**：点击左侧栏顶部的 **中文 / EN** 按钮即可实时切换全部界面、「关于本软件」弹窗与报错文案（Windows 中文系统且检测到中文字体时默认中文）。

---

## 核心技术原理深度剖析

### 1. 复变函数字符串如何变成可运行的计算公式？（AST 与双路转译）

用户在输入框键入的公式（例如 `-z^2 + exp(i*z)`）本质上只是普通文本。[`src/ComplexParser.cpp`](src/ComplexParser.cpp) 通过手写的**递归下降语法分析器（Recursive Descent Parser）**，将其编译为可供 CPU 与 GPU 共同消费的多态**抽象语法树（AST）**：

```mermaid
flowchart LR
    A["用户公式字符串<br/>如 -z^2 + exp(i*z)"] --> B["递归下降语法分析器<br/>(优先级 / 隐式乘 / 边界防护)"]
    B --> C["候选抽象语法树 AST<br/>(全量校验通过前不替换旧树)"]
    C --> D["CPU 分支: AST::evaluate(z)<br/>std::complex&lt;double&gt; 精确求值"]
    C --> E["GPU 分支: AST::toGLSL()<br/>嵌套 GLSL 函数调用链"]
    E --> F["注入 complex.frag 模板<br/>并驱动 OpenGL 实时编译链接"]
    F -->|成功| G["原子切换 AST 与着色器程序<br/>渲染并写入 FBO 显存缓存"]
    D --> H["高精度指针探测器"]
    G --> I["ImGui 合成画布、坐标轴与侧栏"]
```

- **严谨的语法优先级与词法消歧**：按数学标准分层解析 `加减 Expression` → `乘除/隐式乘 Term` → `一元正负 Unary` → `右结合幂 Power` → `原子因子 Factor`。因此 `-z^2` 准确解析为 `-(z^2)`，`2^-3` 解析为 `2^(-3)`；词法阶段对 `e`/`E` 做前瞻判断，准确区分科学计数法（`1e-3`、`2e+3`）与隐式乘法（`2e`、`2exp(z)`）。
- **一棵树、两套后端**：
  - **CPU 后端（`evaluate`）**：递归遍历 AST，使用 `std::complex<double>` 进行 64 位双精度求值并处理奇点，为指针探测器提供精确数值；
  - **GPU 后端（`toGLSL`）**：将同一棵树横向翻译成匹配着色器数值宏（`Complex` / `NUM(...)`）的 GLSL 表达式。例如 `-z^2 + exp(i*z)` 会被翻译为：
    ```glsl
    complex_add((-(complex_pow(z, Complex(NUM(2.0), NUM(0.0))))), complex_exp(complex_mul(Complex(NUM(0.0), NUM(1.0)), z)))
    ```
- **原子生效与精准诊断**：每次修改公式都会先在独立的候选解析器中构建 AST，并完成 GPU 着色器编译和链接，全部通过后才同步激活新 AST 与新着色器程序。编辑半途中出错时，画布与探针共同保持上一次有效公式，同时通过结构化错误码 `ParseErrorCode` 按当前语言精确标出出错列号。

---

### 2. 在只懂实数的显卡上构建复变数学库（解析拓延与数值稳定化）

GLSL 着色器语言原生只面向实数向量运算，没有复数类型。[`shaders/complex.frag`](shaders/complex.frag) 以二维向量表示复数 $z = x + iy$（显卡支持 `GL_ARB_gpu_shader_fp64` 时启用 `dvec2` 混合精度，否则使用 `vec2`），依据解析拓延理论实现了完整的 GPU 复数算子库：

- **缩放防溢除法与模长**：`complex_div` 与 `magnitude` 均先按最大分量 $m = \max(|x|, |y|)$ 缩放后再平方求和，避免大数提前上溢或极小数下溢，并保护精确除零。
- **抗相消误差平方根**：`complex_sqrt` 先用 $\sqrt{(|z| + |x|)/2}$ 计算较大分量，再通过 $y / (2t)$ 推导出另一分量，消除负实轴附近相近大数相减造成的精度损失。
- **欧拉公式推广与一般复数幂**：
  - $\exp(x + iy) = e^x(\cos y + i\sin y)$
  - $\ln(z) = \ln|z| + i\arg(z)$，结合缩放模长与坐标轴精确辐角计算
  - 一般复数幂按 $a^b = \exp(b \cdot \ln a)$ 实现（平方运算走直接复数乘法快速路径）
  - $\sin(x + iy) = \sin x\cosh y + i\cos x\sinh y$，并通过对称恒等式优雅导出 $\sinh$、$\cosh$ 与 $\tanh$。
- **复对数反三角与极点稳定化**：
  - $\arcsin(z) = -i\ln\!\left(iz + \sqrt{1 - z^2}\right)$ 与 $\arccos(z) = \frac{\pi}{2} - \arcsin(z)$，配合主值分支对称处理；
  - $\arctan(z) = \frac{i}{2}\ln\!\left(\frac{i+z}{i-z}\right)$，通过 `mod(diff.y + PI, 2.0 * PI) - PI` 收拢相位，保证 $\pm i$ 处竖直分支切割线干净利落；
  - $\tan(z)$ 在极点邻域使用局部洛朗展开近似，在 $|y| > 20$ 时直接切入解析渐近值 $\pm i$（同理 $\tanh(z)$ 在 $|x| > 20$ 时取 $\pm 1$），杜绝 `Inf / Inf = NaN` 伪影。

---

### 3. 显卡等硬件是如何一步步配合调用起来的？（完整 GPU 渲染管线）

同样是渲染高分辨率复平面，CPU 逐像素计算往往卡顿到几帧，而本程序能保持丝滑交互与极低待机功耗，核心在于 [`src/main.cpp`](src/main.cpp) 对 CPU、内存、显卡驱动与 GPU 并行硬件的协同调度：

```mermaid
flowchart TD
    CPU["CPU 端 (main.cpp)<br/>1. 解析表达式 → 生成 GLSL 字符串<br/>2. 替换常驻内存的 complex.frag 占位符"]
    DRV["OpenGL 驱动内置 JIT 编译器<br/>glCompileShader + glLinkProgram<br/>→ 现场编译为本机 GPU 原生指令 (SASS / ISA)"]
    GEO["极简静态几何 (启动时一次性上传显存)<br/>VBO / VAO：仅 2 个铺满画布的三角形 (6 个顶点)"]
    UNI["轻量 Uniform 参数下发<br/>高位/低位视口中心、缩放、画布尺寸、着色选项"]
    RAST["GPU 光栅化硬件 (Rasterizer)<br/>将 2 个三角形展开为百万级像素片元<br/>自动硬件插值 TexCoords ∈ [0,1]²"]
    SM["GPU 着色器核心阵列 (SIMT 大规模并行)<br/>数千硬件线程同时执行 complex.frag：<br/>像素坐标 → 复数 z → evaluate_fz(z) → HSL/RGB → 写入 FBO 纹理"]
    COMP["FBO 纹理复用与事件驱动呈现<br/>1. 仅移动鼠标探针时直接复用已渲染的画布纹理<br/>2. Dear ImGui 叠加侧栏、缓存纹理图例与裁切坐标轴<br/>3. VSync 翻转缓冲 (glfwSwapBuffers) + 空闲事件休眠"]

    CPU --> DRV --> UNI
    GEO --> RAST
    UNI --> SM
    RAST --> SM --> COMP
```

1. **内存模板 + 显卡驱动现场 JIT 编译**：`complex.frag` 仅在启动时从磁盘读入内存一次。用户输入新公式后，CPU 替换占位槽并调用 `glCompileShader` / `glLinkProgram`，由显卡驱动内置编译器现场把 GLSL 编译为当前显卡架构的原生机器码并链接生效。
2. **极简几何投喂 + SIMT 百万像素并发**：就复平面画布本身而言，初始化时只需向显存 VBO/VAO 上传 6 个二维顶点（拼满裁剪空间的 2 个三角形）。每次重绘复平面只需下发少量 Uniform 参数（包含拆分高低位的视口中心以提高定位精度）并发出 **1 次** `glDrawArrays(GL_TRIANGLES, 0, 6)`。GPU 光栅化硬件为每个物理像素生成片元并插值坐标，随后调度成百上千个流处理器以 **SIMT（单指令多线程）** 并发算完所有像素的颜色。
3. **离屏 FBO 画布缓存与事件驱动节能**：着色器结果先绘制到离屏帧缓冲纹理（`plotTexture`），仅在公式、视口、窗口尺寸或着色参数改变时重算；单纯移动鼠标探针时直接贴图复用，图例也以 OpenGL 纹理缓存。配合 VSync（`glfwSwapInterval(1)`）和 `glfwWaitEvents()` 事件驱动唤醒，静止时几乎零 CPU/GPU 占用。
4. **单工程双语与高 DPI 适配**：主要中英文界面文案与诊断格式化集中在 [`src/Localization.h`](src/Localization.h)，通过 ImGui `###` 稳定 ID 保证切换语言不重置控件状态；启动时一次性注册简体中文、ASCII 与数学符号（`π ∠ · ± ∞ − ×`）字形范围并提供多系统字体自动回退，切换语言无需重新加载字体，并动态适配系统 DPI。

---

## 从源码构建

### 环境要求
- 支持 C++17 的编译器（MSVC、GCC 或 Clang）
- CMake ≥ 3.20（推荐配合 Ninja）
- 支持 OpenGL 3.3 Core 的显卡驱动
- 通过 **vcpkg**（或系统包管理器）安装：`glad`、`glfw3`、`imgui`（启用 `glfw-binding` 与 `opengl3-binding`，vcpkg 默认已包含 `imgui_stdlib`）

### 编译命令（Windows + MSVC + vcpkg）

常规动态构建（`x64-windows`）：

```powershell
cmake -S . -B out/build/x64-Release -G Ninja `
  -DCMAKE_BUILD_TYPE=RelWithDebInfo `
  -DCMAKE_TOOLCHAIN_FILE=C:/vcpkg/scripts/buildsystems/vcpkg.cmake

cmake --build out/build/x64-Release
.\out\build\x64-Release\ComplexVisualizer.exe
```

纯单文件静态构建（`x64-windows-static`，内嵌着色器与静态运行库 `/MT`）：

```powershell
cmake -S . -B out/build/x64-Static -G Ninja `
  -DCMAKE_BUILD_TYPE=Release `
  -DCOMPLEX_STATIC_RUNTIME=ON `
  -DVCPKG_TARGET_TRIPLET=x64-windows-static `
  -DCMAKE_TOOLCHAIN_FILE=C:/vcpkg/scripts/buildsystems/vcpkg.cmake

cmake --build out/build/x64-Static
```

构建时通过 [`cmake/embed_shaders.cmake`](cmake/embed_shaders.cmake) 自动将着色器源码内嵌到可执行程序中（开发调试时若同级存在 `shaders/` 文件夹仍会优先加载外部文件）。

---

## 目录结构

```text
ComplexVisualizer_v2/
├── cmake/
│   └── embed_shaders.cmake  # 构建期自动生成内嵌 GLSL 着色器头文件
├── images/                  # 高清纯画面渲染插图
├── shaders/
│   ├── complex.vert         # 全画布裁剪空间顶点着色器
│   └── complex.frag         # GPU 复数数学库与域着色片元模板
├── src/
│   ├── ComplexParser.h      # AST 节点接口、解析器声明与结构化错误码
│   ├── ComplexParser.cpp    # 递归下降解析器、CPU 双精度求值与 GLSL 转译器
│   ├── Localization.h       # 中英双语静态文案表与错误码本地化格式化
│   ├── ThirdPartyLicenses.h # 内嵌第三方开源组件英文许可证全文
│   └── main.cpp             # GLFW/OpenGL 生命周期、FBO 缓存、高 DPI 界面与弹窗
├── CMakeLists.txt           # CMake 构建脚本（含着色器与许可证自动同步）
├── CMakeSettings.json       # Visual Studio CMake 环境配置
├── LICENSE                  # MIT 开源许可证（TTT Lab）
└── THIRD_PARTY_LICENSES.txt # 第三方开源组件声明（Dear ImGui、GLAD、GLFW）
```

## 开源许可

本项目采用 [MIT License](LICENSE) 开源 — Copyright © 2026 TTT Lab ([tttlab.com](https://tttlab.com))。  
第三方开源组件版权与许可声明见 [THIRD_PARTY_LICENSES.txt](THIRD_PARTY_LICENSES.txt)。
