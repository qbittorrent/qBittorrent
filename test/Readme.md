# Test suite

To run tests, add `-DTESTING=ON` argument when invoking cmake, then build the app as usual. \
After building, run `cmake --build <build> --target check` where `<build>` is your cmake build directory.

## Optional Material controls

With Qt Quick Test and the Qt Quick Controls Material style installed, run
`qmltestrunner -input test/quick` from the source directory. Use Qt 6.10 or later.
