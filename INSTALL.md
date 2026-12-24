# Development
This guide explains how to build and install the QtAliceVision plugins.

> [!TIP]
> Prebuilt packages for Linux and Windows are published on the [GitHub releases](https://github.com/alicevision/QtAliceVision/releases) page:
> the `nightly` pre-release is rebuilt against the AliceVision nightly, and each release branch publishes a `v<version>` (pre-)release
> built against an AliceVision release. The release notes list the Qt version and the AliceVision archive each package was built with.


## Requirements
QtAliceVision requires:
* [CMake](https://cmake.org/) (>= 3.30)
* A C++20 compiler (the CI uses GCC 12 on Linux and Microsoft Visual Studio 2022 on Windows)
* [Qt6](https://www.qt.io/) (>= 6.8, the CI and Meshroom use **6.12.0**) with the following modules:
  * Qt Charts (`qtcharts`) and Qt Shader Tools (`qtshadertools`) add-ons
  * With Qt >= 6.11, the `qttasktree` add-on also needs to be installed, as other Qt modules depend on it
  * Make sure to use the **same version** as the target application (e.g. [Meshroom](https://github.com/alicevision/Meshroom))
* [AliceVision](https://github.com/alicevision/AliceVision) and its dependencies, built with the same compiler and dependencies as QtAliceVision
  * [OpenImageIO](https://github.com/AcademySoftwareFoundation/OpenImageIO), with OpenEXR and RAW support (used by the image IO plugin and the 3D viewer)
  * [Alembic](https://github.com/alembic/alembic), for `.abc` SfMData files
* For the 3D viewer (`meshViewer`, can be disabled with `-DBUILD_MESHVIEWER=OFF`):
  * [Assimp](https://github.com/assimp/assimp)
  * [Embree](https://github.com/RenderKit/embree)
* On Linux, `spirv-tools` (`spirv-opt`) to build the optimized shaders

> [!NOTE]
> The simplest way to get matching dependencies is to use the AliceVision binary packages from its
> [releases](https://github.com/alicevision/AliceVision/releases) along with the dependencies they were built with:
> on Linux, the `alicevision-deps` Docker image used by the AliceVision CI; on Windows, the prebuilt
> [vcpkg](https://github.com/alicevision/vcpkg/releases) packages (`x64-windows-release`).
> This is what the [CI workflows](.github/workflows) do.


## Build options

| Option              | Default | Description |
|---------------------|---------|-------------|
| `BUILD_SFM`         | `ON`    | `AliceVision` QML module (`qtAliceVisionPlugin`): SfM data, features, statistics and image viewers |
| `BUILD_IMAGEIO`     | `ON`    | OpenImageIO-based Qt image format plugin (`qtAliceVisionImageIOPlugin`) |
| `BUILD_MESHVIEWER`  | `ON`    | `meshViewer` QML module: RHI-based 3D viewer (requires Assimp and Embree) |
| `BUILD_CURVEVIEWER` | `ON`    | `CurveViewer` QML module (`curveViewerPlugin`): curve and timeline viewer |


## Build instructions

In the following steps, replace `<INSTALL_PATH>` with the installation path of your choice.


### Linux

```bash
export QT_DIR=/path/to/Qt/6.12.0/gcc_64
export AV_DIR=/path/to/AliceVision/install
export AV_DEPS_DIR=/path/to/AliceVision/dependencies/install

cmake -B build -S . -G Ninja \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_PREFIX_PATH="$QT_DIR;$AV_DEPS_DIR" \
    -DAliceVision_DIR=$AV_DIR/share/aliceVision/cmake \
    -DCMAKE_INSTALL_PREFIX=<INSTALL_PATH>
cmake --build build -j$(nproc)
cmake --install build
```


### Windows

From a Visual Studio x64 developer command prompt, using Qt 6.12.0 (installed through the official installer or
[aqtinstall](https://github.com/miurahr/aqtinstall)) and the vcpkg dependencies AliceVision was built with:

```bat
set QT_DIR=C:/path/to/Qt/6.12.0/msvc2022_64
set AV_DIR=C:/path/to/AliceVision/install
set VCPKG_DIR=C:/path/to/vcpkg/x64-windows-release

cmake -B build -S . -G Ninja ^
    -DCMAKE_BUILD_TYPE=Release ^
    -DCMAKE_TOOLCHAIN_FILE=%VCPKG_DIR%/scripts/buildsystems/vcpkg.cmake ^
    -DVCPKG_TARGET_TRIPLET=x64-windows-release ^
    -DVCPKG_MANIFEST_MODE=OFF ^
    -DCMAKE_PREFIX_PATH=%QT_DIR% ^
    -DAliceVision_DIR=%AV_DIR%/share/aliceVision/cmake ^
    -DCMAKE_INSTALL_PREFIX=<INSTALL_PATH>
cmake --build build
cmake --install build
```

> [!NOTE]
> If AliceVision was built with CUDA, the CUDA Toolkit must be installed so that the CUDA libraries referenced by the CMake
> configurations of AliceVision and its dependencies (e.g. OpenCV) can be resolved: add `-DCUDAToolkit_ROOT=<CUDA_PATH>` if
> it is not found automatically. Nothing in QtAliceVision is compiled with CUDA.

> [!NOTE]
> Visual Studio solutions can be generated instead of Ninja files with `-G "Visual Studio 17 2022"`.


### Docker

The [`docker`](docker) folder contains scripts to build QtAliceVision on top of the `alicevision/alicevision` Docker images
(Rocky Linux and Ubuntu). From the root of the repository:

```bash
# Rocky Linux 9
AV_VERSION=<alicevision_version> docker/build-rocky.sh
# Ubuntu 22.04
AV_VERSION=<alicevision_version> docker/build-ubuntu.sh
# Both
AV_VERSION=<alicevision_version> docker/build-all.sh
```

`CUDA_VERSION` (default `12.8.0`), `QT_VERSION` (default `6.12.0`) and `CONTAINER_ENGINE` (`docker` or `podman`) can be overridden.
The resulting `alicevision/qtalicevision` image installs the plugins in `/opt/qtAliceVision_install` and sets
`QML2_IMPORT_PATH` and `QT_PLUGIN_PATH` accordingly.


## Installed layout

```
<INSTALL_PATH>
├── qml
│   ├── AliceVision    # "import AliceVision": qtAliceVisionPlugin, qmldir, qmltypes
│   ├── meshViewer     # "import meshViewer": meshViewer plugin, qmldir
│   └── CurveViewer    # "import CurveViewer": curveViewerPlugin, qmldir
├── imageformats       # qtAliceVisionImageIOPlugin
└── include            # qtAliceVision, qtAliceVisionImageIO and curveViewer headers
```


## Usage
Once built, set up these environment variables before launching your application:

```bash
# Windows:
set QML2_IMPORT_PATH=<INSTALL_PATH>/qml;%QML2_IMPORT_PATH%
set QT_PLUGIN_PATH=<INSTALL_PATH>;%QT_PLUGIN_PATH%

# Linux:
export QML2_IMPORT_PATH=<INSTALL_PATH>/qml:$QML2_IMPORT_PATH
export QT_PLUGIN_PATH=<INSTALL_PATH>:$QT_PLUGIN_PATH
```

The AliceVision libraries and their dependencies must also be found at runtime (`LD_LIBRARY_PATH` on Linux, `PATH` on Windows).
