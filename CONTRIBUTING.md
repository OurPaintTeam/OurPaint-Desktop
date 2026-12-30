# Contributing to OurPaint Desktop

Open pull requests against **`OurPaintTeam/OurPaint-Desktop:dev`**.
Small fixes, documentation improvements and regression tests are welcome.
You can submit a focused fix directly without opening an issue first.

## Before you start

Search [existing issues](https://github.com/OurPaintTeam/OurPaint-Desktop/issues)
and [open pull requests](https://github.com/OurPaintTeam/OurPaint-Desktop/pulls)
for related work.

- **Reporting a bug?** Include your OS, branch or commit, steps to reproduce,
  expected behavior and actual result. For geometry bugs, a small sketch or
  the exact coordinates and constraints can help others reproduce the problem.
- **Planning a larger change?** Start with an issue or draft PR, especially
  for changes to public APIs, module boundaries or the document format.
  Describe the problem, your proposed approach and compatibility concerns.
- **Adding a library?** Check the [dependency review process](#new-libraries)
  before you start integrating it.

## Set up a branch

[Fork the repository](https://github.com/OurPaintTeam/OurPaint-Desktop/fork).
Replace `YOUR-USERNAME` with your GitHub username and choose a branch name
that describes your change. These commands also work if your fork only
contains the default branch.

```sh
git clone https://github.com/YOUR-USERNAME/OurPaint-Desktop.git
cd OurPaint-Desktop
git remote add upstream https://github.com/OurPaintTeam/OurPaint-Desktop.git
git fetch upstream
git switch --no-track -c fix/line-preview upstream/dev
git submodule update --init --recursive
```

For code changes, follow the setup instructions for
[Linux](README.md#building-on-linux) or [Windows](README.md#building-on-windows).

## Keep the change focused

Aim for one logical change per PR. Include the tests and documentation needed
to understand it. Separate unrelated refactoring, formatting and dependency
updates. For example, a fix to a tool's snap preview can be reviewed
independently of a redesign of the tool API.

- Keep CAD logic in `src/core` independent of Qt and graphics APIs.
  Coordinate tools and documents in `src/app` and keep rendering code in
  `src/render`.
- The [UI](https://github.com/OurPaintTeam/OurPaint-Desktop-UI) and
  [DCM](https://github.com/OurPaintTeam/OurPaintDCM) are Git submodules.
  Submit changes to their source in the corresponding repository. If Desktop
  needs a new submodule revision, link the related change and explain the update.
- Review every change you submit, including code suggested by AI tools.
  Be ready to explain how it works, why it is needed and how you checked it.

## Coding standards

We use C++20 and follow the [Google C++ Style Guide](https://google.github.io/styleguide/cppguide.html),
with project-specific formatting overrides defined in [.clang-format](.clang-format)
and the conventions listed below.

- Run `clang-format` using the repository's [.clang-format](.clang-format)
  (it takes precedence over the default Google formatting rules) and format
  only the code you touch.
- Write all code comments in English.
- Use UpperCamelCase for new `.h` and `.cc` files, such as `UserProfile.h`
  and `UserProfile.cc`. Keep the `.cc` extension in components that use it.
- Before renaming a function, class or file, check all dependencies and
  references. Use refactoring tools where possible, update affected callers,
  build files and documentation, and test the affected behavior.

### New libraries

Explain why existing facilities are insufficient and how the proposed
library affects supported platforms and build size. At least three
contributors must review and discuss the proposal before integration.

## Check your work

For behavior changes, add or update a focused GoogleTest case where practical.
Look in [tests/core](tests/core) and [tests/app](tests/app). Register new test
executables with `add_ourpaint_test` in the corresponding `CMakeLists.txt`.

For a Release build configured in `build` as described in the README, use
the same targets and test label as [Desktop CI](.github/workflows/ci.yml).

```sh
cmake --build build --target ourpaint_qt ourpaint_tests --parallel 2
ctest --test-dir build -C Release -L "^ourpaint$" --output-on-failure --no-tests=error
```

For a documentation-only change, check the links and Markdown preview.
If you could only check part of a change, say what remains unverified.

## Open a pull request

After committing your changes, review the diff and push your branch to your fork.

```sh
git diff --stat upstream/dev...HEAD
git diff --check upstream/dev...HEAD
git push -u origin HEAD
```

On GitHub, select **OurPaintTeam/OurPaint-Desktop** as the base repository
and **`dev`** as the base branch. Check the **Files changed** tab for
unintended edits, generated files or submodule updates.

Give the PR a descriptive title. You can use this outline for the description.

```markdown
## Problem
What went wrong or what was missing? Link the issue if there is one.

## Changes
What changed and why? Mention any compatibility or migration concerns.

## Verification
How can a reviewer reproduce the result? List checks you ran, their
results and any limitations. Include screenshots for visual changes when useful.
```

During review, push follow-up commits to the same branch. If you disagree
with a suggestion, explain the trade-off and share a concrete example or
an alternative that addresses the concern.

## LLM or AI contributions

AI generated contributions are not usually accepted. The codebase here is complex. As of 2026, LLMs tend to generate excessive code that requires a lot of review and changes. The maintainers do not want to babysit LLMs (especially with you as a proxy). Walking a human through a PR may be worthwhile, since you can actually learn from the discussion which might make you a better future contributor. Fixing LLM slop is usually a waste of our time.
