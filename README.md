# QtAliceVision - AliceVision/OIIO plugins for Qt

QtAliceVision is a set of C++ plugins for Qt 6, used by [Meshroom](https://github.com/alicevision/Meshroom), providing:
  - QML modules to load and visualize [AliceVision](https://github.com/alicevision/AliceVision) data in 2D and 3D
  - an [OpenImageIO](https://github.com/AcademySoftwareFoundation/OpenImageIO) backend for image IO in Qt.

Currently available:
  - [X] `AliceVision` QML module
    - SfM data models: `MSfMData`, `MFeatures`, `MTracks`
    - Features viewer: features (position, scale, orientation), matches, tracks and landmarks, with filters on scale, track length and inliers
    - Statistics: per view (reprojection errors, observations histograms) and global SfM statistics (landmarks/matches, reprojection errors, observations per view)
    - Float image viewer: images with floating point precision, dynamic gain/gamma, channel selection, image sequence caching, lens distortion grid and fisheye cropping
    - Phong image viewer: shading of an albedo with its normal map, with an adjustable light direction
    - Panorama viewer: assembling the views of a panorama from an SfMData
  - [X] `meshViewer` QML module: RHI-based 3D viewer
    - Meshes (formats supported by [Assimp](https://github.com/assimp/assimp)), with textures and several shading and wireframe modes
    - SfMData point clouds and cameras, depth maps, images seen through AliceVision cameras
    - Grid, axis, point locators and box manipulator layers
    - Perspective/orthographic and AliceVision cameras, orbit navigation and picking
  - [X] `CurveViewer` QML module
    - Curves with envelopes (min/max, mean +/- sigma) and color bands, playhead and range selection
    - Camera trajectories (position and rotation per frame) loaded from SfMData files
  - [X] OIIO backend (Qt image format plugin)
    - Read RAW images from DSLRs
    - Read intermediate files of the AliceVision framework stored in EXR format


## License

The project is released under MPLv2, see [**COPYING.md**](COPYING.md).


## Get the project

Get the source code:
```bash
git clone https://github.com/alicevision/QtAliceVision.git
cd QtAliceVision
```
See [**INSTALL.md**](INSTALL.md) to build and install the project, or download prebuilt packages for Linux and Windows
from the [releases](https://github.com/alicevision/QtAliceVision/releases) page.


## Usage

The QML modules are found by the QML engine once `<INSTALL_PATH>/qml` is in `QML2_IMPORT_PATH`
(see [**INSTALL.md**](INSTALL.md#usage)).

### AliceVision data visualization

```js
import AliceVision 1.0
```

 - Create an `MSfMData` object to get access to the SfM information:

```js
MSfMData {
  id: sfmData
  sfmDataPath: "/path/to/SfM/sfmData.abc"
}
```

 - Create an `MFeatures` object to load the features of some views:

```js
MFeatures {
  id: features
  featureFolders: ["/path/to/FeatureExtraction/UID/"]
  viewIds: [101245654]
  describerTypes: ["dspsift"]
}
```

 - Create an `MTracks` object to load all matches and get access to tracks information, either from the matching folders or from a tracks file:

```js
MTracks {
  id: tracks
  matchingFolders: ["/path/to/FeatureMatching/UID/"]
}
```

 - Create a `FeaturesViewer` to visualize the features of a view, and optionally their matches, tracks and landmarks:

```js
FeaturesViewer {
  currentViewId: 101245654
  describerType: "dspsift"
  mfeatures: features
  mtracks: tracks
  msfmData: sfmData
  featureDisplayMode: FeaturesViewer.OrientedSquares
  featureColor: "blue"
  landmarkColor: "red"
  displayTracks: true
}
```

 - Create an `MSfMDataStats` to display global statistics about your SfMData:

```js
MSfMDataStats {
  msfmData: sfmData
  mTracks: tracks
}
```

 - Create an `MViewStats` to display statistics about a specific View of your SfMData:

```js
MViewStats {
  msfmData: sfmData
  viewId: 451244710
}
```

 - Create a `FloatImageViewer` to display an image with floating point precision, allowing to dynamically adjust the gain and gamma:

```js
FloatImageViewer {
  source: "/path/to/image.exr"
  gamma: 1.0
  gain: 1.0
  width: textureSize.width || 500
  height: textureSize.height || 500
  channelMode: FloatImageViewer.RGB
}
```

 - Create a `PhongImageViewer` to shade an albedo image with its normal map:

```js
PhongImageViewer {
  sourcePath: "/path/to/albedo.exr"
  normalPath: "/path/to/normals.exr"
  lightYaw: 45.0
  lightPitch: 30.0
}
```

### 3D visualization

 - Create a `SceneView` with the layers to draw, in draw order. A camera (`cameraInfo`) and a camera motion (`motionInfo`) must be provided:

```js
import meshViewer 1.0

SceneView {
  anchors.fill: parent
  cameraInfo: BaseCameraInfo { fov: 45 }
  motionInfo: OrbitMotionInfo { id: orbit }
  layers: [
    GridLayer {},
    AxisLayer {},
    MeshLayer {
      mesh: MeshObject { source: "/path/to/mesh.obj" }
      shadingMode: MeshLayer.MeshShaded
      wireframeMode: MeshLayer.Overlay
    },
    SfmDataLayer {
      sfmData: SfmDataObject { source: "/path/to/sfmData.sfm" }
      pointSize: 2.0
    },
    DepthmapLayer {
      source: "/path/to/depthMap.exr"
    }
  ]
}
```

### Curves visualization

 - Create a `CurveViewer` to display curves, e.g. the camera trajectory of an SfMData file:

```js
import CurveViewer 1.0

CurveViewer {
  model: CurveModel { id: curves }
  Component.onCompleted: curves.loadFromSfmData("file:///path/to/cameras.sfm")
}
```

### OpenImageIO backend

When `<INSTALL_PATH>` is added to the `QT_PLUGIN_PATH`, all the supported image files (EXR and RAW formats) are loaded through this plugin.
