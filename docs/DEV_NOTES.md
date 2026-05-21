# Development Notes

This document is a quick reference guide for development conventions in this project. It covers code style, TODO formatting, and commonly used tags to ensure consistency and maintainability.

## Codestyle

Comet’s C++ style is based on the [Google C++ Style Guide](https://google.github.io/styleguide/cppguide.html), with a few project-specific conventions.

## TODOs

TODOs should follow the format below for clarity and uniformity:

```cpp
// TODO(author): Brief message describing the task.
// Tags: tag1 tag2 tag3
// A longer explanation if necessary, with each line no longer than 80
// characters.
```

Tags and longer explanations are optional.

### Commonly Used Tags

These tags are used to categorize TODOs based on technical themes or concerns:

* `concurrency`: Marks tasks related to concurrent programming challenges.
* `lockfree`: Indicates tasks involving lock-free data structures or algorithms.
* `job`: Refers to tasks involving job scheduling or task management.

## Run the asset compiler smoke test

After building `comet_assetc` with tests enabled, run just its CLI smoke test:

```sh
ctest --test-dir build/linux-debug -R '^comet_assetc_smoke$' --output-on-failure
```

Use your preset's build directory. For multi-config builds, add `-C Debug`
(or the configuration you built).
