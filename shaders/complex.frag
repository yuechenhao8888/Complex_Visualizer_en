#version 330 core
#ifdef USE_FP64
#extension GL_ARB_gpu_shader_fp64 : require
#define Real double
#define Complex dvec2
#define NUM(x) x ## LF
#else
#define Real float
#define Complex vec2
#define NUM(x) x
#endif

out vec4 FragColor;
in vec2 TexCoords;
uniform vec2 u_center;
uniform vec2 u_centerLow;
uniform float u_zoom;
uniform vec2 u_screenSize;
uniform int u_colorMode;
uniform int u_showContours;
uniform int u_cartesianStyle;
uniform int u_useBlueSign;

#define PI 3.14159265359

bool invalid = false;

Complex undefinedValue() {
    invalid = true;
    return Complex(uintBitsToFloat(0x7fc00000u));
}

Real magnitude(Complex c) {
    Real m = max(abs(c.x), abs(c.y));
    if (m == 0.0) return Real(0.0);
    Complex scaled = c / m;
    return m * sqrt(dot(scaled, scaled));
}

float angleOf(Complex c) {
    if (c.y == 0.0) return c.x < 0.0 ? PI : 0.0;
    if (c.x == 0.0) return c.y < 0.0 ? -PI * 0.5 : PI * 0.5;
    return atan(float(c.y), float(c.x));
}

Complex complex_add(Complex a, Complex b) {
    return a + b;
}

Complex complex_sub(Complex a, Complex b) {
    return a - b;
}

Complex complex_mul(Complex a, Complex b) {
    return Complex(a.x * b.x - a.y * b.y, a.x * b.y + a.y * b.x);
}

Complex complex_div(Complex a, Complex b) {
    Real m = max(abs(b.x), abs(b.y));
    if (m == 0.0) return undefinedValue();
    a /= m;
    b /= m;
    return Complex(dot(a, b), a.y * b.x - a.x * b.y) / dot(b, b);
}

Complex complex_exp(Complex c) {
    if (any(isnan(c)) || any(isinf(c))) return undefinedValue();
    float r = exp(float(c.x));
    if (isinf(r)) return undefinedValue();
    if (r == 0.0) return Complex(0.0);
    return Complex(r * vec2(cos(float(c.y)), sin(float(c.y))));
}

Complex complex_log(Complex c) {
    Real m = max(abs(c.x), abs(c.y));
    if (m == 0.0) return undefinedValue();
    Complex scaled = c / m;
    float logR = log(float(m)) + 0.5 * log(float(dot(scaled, scaled)));
    if (isinf(logR)) return undefinedValue();
    return Complex(logR, angleOf(scaled));
}

Complex complex_log10(Complex c) {
    return complex_log(c) / log(10.0);
}

Complex complex_pow(Complex a, Complex b) {
    if (a == Complex(0.0)) {
        if (b.x > 0.0) return Complex(0.0);
        return undefinedValue();
    }
    if (b == Complex(2.0, 0.0)) return complex_mul(a, a);
    return complex_exp(complex_mul(b, complex_log(a)));
}

Complex complex_sqrt(Complex c) {
    if (c == Complex(0.0)) return Complex(0.0);
    Real t = sqrt(magnitude(c) * 0.5 + abs(c.x) * 0.5);
    if (c.x >= 0.0) return Complex(t, c.y / (2.0 * t));
    return Complex(abs(c.y) / (2.0 * t), c.y < 0.0 ? -t : t);
}

Complex complex_sin(Complex c) {
    vec2 v = vec2(c);
    if (abs(v.y) > 88.7) return undefinedValue();
    return Complex(sin(v.x) * cosh(v.y), cos(v.x) * sinh(v.y));
}

Complex complex_cos(Complex c) {
    vec2 v = vec2(c);
    if (abs(v.y) > 88.7) return undefinedValue();
    return Complex(cos(v.x) * cosh(v.y), -sin(v.x) * sinh(v.y));
}

Complex complex_tan(Complex c) {
    Real halfPi = NUM(1.5707963267948966);
    Real pole = (2.0 * floor(abs(c.x) / (2.0 * halfPi)) + 1.0) * halfPi;
    Real delta = abs(c.x) - pole;
#ifdef USE_FP64
    if (c.y == 0.0 && abs(delta) <= pole * 5e-16) return undefinedValue();
#else
    if (c.y == 0.0 && abs(delta) <= min(1e-5, pole * 1.2e-7)) return undefinedValue();
#endif
    if (abs(c.y) > 20.0) return Complex(0.0, sign(c.y));
    if (abs(delta) < 0.001 && abs(c.y) < 0.001) {
        Complex offset = Complex(sign(c.x) * delta, c.y);
        return offset / 3.0 - complex_div(Complex(1.0, 0.0), offset);
    }
    return complex_div(complex_sin(c), complex_cos(c));
}

Complex complex_sinh(Complex c) {
    return complex_sin(c.yx).yx;
}

Complex complex_cosh(Complex c) {
    return complex_cos(Complex(c.y, -c.x));
}

Complex complex_tanh(Complex c) {
    return complex_tan(c.yx).yx;
}

Complex complex_asin(Complex c) {
    Complex v = Complex(c.x, -abs(c.y));
    Complex root = complex_sqrt(Complex(1.0, 0.0) - complex_mul(v, v));
    if (c.y == 0.0 && c.x < -1.0) root.y = -root.y;
    Complex l = complex_log(Complex(-v.y, v.x) + root);
    return Complex(l.y, c.y < 0.0 ? -l.x : l.x);
}

Complex complex_acos(Complex c) {
    return Complex(PI * 0.5, 0.0) - complex_asin(c);
}

Complex complex_atan(Complex c) {
    if (c.x == 0.0 && abs(c.y) == 1.0) return undefinedValue();
    Complex diff = complex_log(Complex(c.x, 1.0 + c.y)) - complex_log(Complex(-c.x, 1.0 - c.y));
    diff.y = mod(diff.y + PI, 2.0 * PI) - PI;
    if (c.x == 0.0) diff.y = abs(c.y) > 1.0 ? -PI : 0.0;
    return Complex(-diff.y * 0.5, diff.x * 0.5);
}

Complex complex_abs(Complex c) {
    return Complex(magnitude(c), 0.0);
}

Complex complex_arg(Complex c) {
    if (c == Complex(0.0)) return undefinedValue();
    return Complex(angleOf(c), 0.0);
}

Complex complex_conj(Complex c) {
    return Complex(c.x, -c.y);
}

Complex complex_re(Complex c) {
    return Complex(c.x, 0.0);
}

Complex complex_im(Complex c) {
    return Complex(c.y, 0.0);
}

Complex evaluate_fz(Complex z) {
    return USER_EXPRESSION_PLACEHOLDER;
}

float hue2rgb(float p, float q, float t) {
    if (t < 0.0) t += 1.0;
    if (t > 1.0) t -= 1.0;
    if (t < 1.0 / 6.0) return p + (q - p) * 6.0 * t;
    if (t < 1.0 / 2.0) return q;
    if (t < 2.0 / 3.0) return p + (q - p) * (2.0 / 3.0 - t) * 6.0;
    return p;
}

vec3 hslToRgb(float h, float s, float l) {
    if (s == 0.0) return vec3(l);
    float q = l < 0.5 ? l * (1.0 + s) : l + s - l * s;
    float p = 2.0 * l - q;
    float r = hue2rgb(p, q, h / 360.0 + 1.0 / 3.0);
    float g = hue2rgb(p, q, h / 360.0);
    float b = hue2rgb(p, q, h / 360.0 - 1.0 / 3.0);
    return vec3(r, g, b);
}

void main() {
    Complex offset = Complex((TexCoords - 0.5) * u_screenSize) / Real(u_zoom);
    Complex z = Complex(u_center) + (Complex(u_centerLow) + offset);
    vec2 fz = vec2(evaluate_fz(z));

    if (invalid || any(isnan(fz)) || any(isinf(fz))) {
        FragColor = vec4(0.15, 0.15, 0.18, 1.0);
        return;
    }

    vec3 finalColor = vec3(0.0);
    if (u_colorMode == 0) {
        float r = float(magnitude(Complex(fz)));
        if (isinf(r)) {
            FragColor = vec4(0.15, 0.15, 0.18, 1.0);
            return;
        }
        float theta = angleOf(Complex(fz));
        float hue = theta * 180.0 / PI;
        if (hue < 0.0) hue += 360.0;
        float l = 0.5;
        if (r > 0.0 && u_showContours == 1) {
            float logR = log(r + 1e-9);
            float contour = 0.5 + 0.5 * sin(10.0 * logR);
            l = 0.3 + 0.4 * pow(r / (r + 1.0), 0.2) * contour;
        } else {
            l = 0.5 * (1.0 - 1.0 / (1.0 + pow(r, 0.3))) * 2.0;
            if (l > 0.9) l = 0.9;
        }
        finalColor = hslToRgb(hue, 1.0, l);
    } else {
        float a = mod(abs(fz.x), 2.0) * sign(fz.x);
        float b = mod(abs(fz.y), 2.0) * sign(fz.y);
        float rawR, rawG, rawB;
        if (u_cartesianStyle == 0) {
            rawR = 255.0 * (1.0 - sin(abs(a * PI))) / 2.0;
            rawG = 255.0 * (1.0 - sin(abs(b * PI))) / 2.0;
        } else {
            rawR = mod(abs(a * 128.0), 256.0);
            rawG = mod(abs(b * 128.0), 256.0);
        }
        if (u_useBlueSign == 1) {
            if (fz.x >= 0.0 && fz.y >= 0.0)       rawB = 0.0;
            else if (fz.x < 0.0 && fz.y >= 0.0)  rawB = 120.0;
            else if (fz.x < 0.0 && fz.y < 0.0)   rawB = 200.0;
            else                            rawB = 255.0;
        } else {
            rawB = 0.0;
        }
        finalColor = vec3(rawR / 255.0, rawG / 255.0, rawB / 255.0);
    }
    FragColor = vec4(finalColor, 1.0);
}
