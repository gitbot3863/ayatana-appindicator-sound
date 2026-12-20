# Ayatana Appindicator Sound


### Build dependencies:

- `intltool`
- `cmake`
- `cmake-extras`


### Runtime dependencies:

- `glibc`
- `glib2`
- `libayatana-common`
- `libayatana-appindicator-glib`
- `libnotify`
- `dconf`
- `libpulse`


### Release build:

```
cmake -S . -B build
cmake --build build
cmake --install build
```


### Test build:

```
cmake -DCMAKE_BUILD_TYPE=Debug -S . -B build
cmake --build build
ctest --test-dir build
```
