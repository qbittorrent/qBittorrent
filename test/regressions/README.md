# RSS and alternative WebUI regression tests

These tests require Qt 6.10 Core/Test, a C++20 compiler, CMake, and Python 3.
They can run without libtorrent or a configured qBittorrent profile.

```sh
cmake -S test/regressions -B build/regressions -DCMAKE_PREFIX_PATH=/path/to/qt
cmake --build build/regressions
ctest --test-dir build/regressions --output-on-failure -V
```

On Windows, use a compiler matching the Qt installation and place its runtime
and Qt's `bin` directory on `PATH`. Symbolic-link tests need Developer Mode or
symbolic-link privileges. Unsupported link creation is reported as skipped;
junction tests run only on Windows. All filesystem fixtures are temporary.

`extract_sources.py` takes the RSS setting initializer, getter, setter, scheduler,
and the complete `sendWebUIFile()` method directly from production source at
configure time. It does not reimplement the fixes. The tests use real Qt timers,
`CachedSettingValue`, `Path`, filesystem checks, and HTTP exception classes.
Only surrounding application services are replaced: settings storage uses an
in-memory backend, feed downloads are counted, and the final send operation
captures file content. These tests do not exercise HTTP authentication, native
settings serialization, or the full application startup/shutdown sequence.

To verify that the tests detect the original defects, configure a separate build
against an unpatched Git revision; the regression cases should fail there:

```sh
cmake -S test/regressions -B build/regressions-before \
    -DCMAKE_PREFIX_PATH=/path/to/qt -DREGRESSION_SOURCE_REF=d2e0711
cmake --build build/regressions-before
ctest --test-dir build/regressions-before --output-on-failure
```

These focused tests supplement the main `-DTESTING=ON` suite. They do not replace
a complete application build and integration tests with all dependencies.

The RSS interval accepts zero and normalizes negative values to zero, both when
loading settings and in the setter. Zero retains its existing behavior: an
inherited zero interval can continuously rearm the timer and occupy the event
loop. No warning or special handling for zero is added. The no-spin tests cover
positive intervals only; passing tests do not establish that zero is safe.
