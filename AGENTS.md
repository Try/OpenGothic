# OpenGothic contributor instructions

## Contributions

- Read [CONTRIBUTING.md](CONTRIBUTING.md) before editing, including the [C++ formatting rules and example](CONTRIBUTING.md#c-formatting).
- Keep patches small and focused on a single bug or feature.
- Never declare descriptors in any header file, including shared GLSL includes. Declare shader bindings in the shader entry point files.
- GLSL buffer block names carry no semantic meaning. They may use `b<binding>`, such as `b8` for binding 8.
- Never use `atomicCompSwap` in shaders. It is broken on some GPUs.
- Use `#ifndef NAME` for include guards. For other macro checks, use `#if defined(NAME)` and `#if !defined(NAME)`.
- After `#version`, use the following GLSL section order and separate sections with a blank line.
  1. Defines
  2. Extensions
  3. Includes
  4. Global shader layouts, including workgroup size
  5. Constants
  6. Descriptors
  7. Late includes
  8. Varyings
  9. Fragment shader outputs
  10. Code
- In compute shaders, place workgroup-dependent constants such as `const uint NumThreads = gl_WorkGroupSize.x*gl_WorkGroupSize.y*gl_WorkGroupSize.z;` in the constants section.
- Prefer private nested types for helper classes used by a single parent class.
- Avoid nesting a struct inside an already nested type. Declare the helper alongside that type in the enclosing class.
- Declare translation-unit-private functions at file scope with `static` before any class method definitions.
- Avoid recursive lambdas. Use a named function for recursive traversal.
- Use existing constants directly at the point of use. Avoid local `constexpr` aliases that only rename them.
- In UI code, include the headers for the UI controls you use directly.
- Use `string_frm` from `utils/string_frm.h` instead of calling `std::snprintf` directly.
- Write compact, readable code. Reserve comments for deliberate quirks and workarounds, such as reproducing an original game bug for compatibility or handling a graphics driver issue. Explain why the code is needed.
- Do not reverse-engineer the original Gothic executable or its dynamically loaded libraries. Do not inspect the binary data of the executable or those libraries.
- Testing and instrumenting the original game through mods is welcome, including using zSpy and adding `PrintDebug` calls to Daedalus scripts.

## Using clang-format

- Use a trailing return type (`auto f() -> T`) when the written return type exceeds 25 characters.
- Use `auto` for a variable when its explicit type would exceed 25 characters and the initializer can deduce the intended type. Preserve any required `const` and reference qualifiers.
- Use clang-format 21 or newer on new and edited C++ code. From the repository root, preview the affected lines with `clang-format --style=file --lines=<start>:<end> path/to/file.cpp`. The root [`.clang-format`](.clang-format) aligns related declarations and uses Whitesmiths to indent closing braces. It skips lines containing an opening brace to preserve its placement.
- Review the preview before applying it. Keep formatting changes within the code you edit, since a line range can affect surrounding lines. Check access labels, class members, and method bodies against the [C++ formatting rules](CONTRIBUTING.md#c-formatting), and correct any indentation drift by hand.
- Use braces when an `if` condition spans multiple lines. If any branch of an `if`/`else if`/`else` chain uses braces, use braces on every branch.
- Align a standalone scope's closing brace with its opening brace. Correct this by hand if clang-format indents the closing brace.

## Exe isolation

- Keep agent executables separate from user builds. Use distinct executable names, such as `Spacer-codex.exe` for agent builds and `Spacer.exe` for user builds.
