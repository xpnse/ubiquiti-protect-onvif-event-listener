# ColorIdentifier (iOS)

A small SwiftUI iOS app that identifies the hex color at any pixel of a photo
(library or camera), names it via the
[meodai/color-names](https://github.com/meodai/color-names) dataset, and saves
the result with a thumbnail of the source image. Each saved color opens
quick-jump links to several external sites.

## Features

- Pick a photo from the library (`PhotosPicker`) or take a new one (camera).
- Tap or drag anywhere on the image to sample a pixel — the closest named
  color from the bundled `colornames.json` is shown live.
- Save to the on-device history (`SwiftData`). Each entry stores hex, name,
  pick coordinates, and a re-encoded JPEG thumbnail.
- Detail view shows the swatch and one-tap links to:
  - https://filamentcolors.xyz/library/?f=&lt;hex&gt;
  - https://app.polymaker.com/?c=&lt;hex&gt;&m=&lt;materials&gt;
  - https://3dfilamentprofiles.com/filaments/all?q=&lt;HEX&gt;
  - https://colorkit.co/color/&lt;hex&gt;/
  - https://www.colorhexa.com/&lt;hex&gt;

## Requirements

- Xcode 16 or later (the project uses `PBXFileSystemSynchronizedRootGroup`,
  introduced in Xcode 16).
- iOS 17.0 deployment target (SwiftData + modern PhotosPicker APIs).

## Building

```bash
open ios/ColorIdentifier/ColorIdentifier.xcodeproj
```

In Xcode:
1. Select the **ColorIdentifier** scheme.
2. Set a development team in *Signing & Capabilities* if you want to run on a
   physical device. The bundle id defaults to `com.example.ColorIdentifier` —
   change it before signing.
3. Run on a simulator (camera will fall back to the photo library) or device.

## Project layout

```
ios/ColorIdentifier/
├── ColorIdentifier.xcodeproj/        Xcode project (synchronized folder)
└── ColorIdentifier/
    ├── ColorIdentifierApp.swift      @main entry point + ModelContainer
    ├── Models/
    │   ├── ColorEntry.swift          @Model for the SwiftData store
    │   └── ColorNameDatabase.swift   Loads colornames.json, nearest-RGB lookup
    ├── Services/
    │   ├── CameraPicker.swift        UIImagePickerController bridge
    │   ├── ExternalLinks.swift       URL builders for the 5 external sites
    │   └── ImageColorPicker.swift    Pixel sampling + image normalization
    ├── Views/
    │   ├── ColorDetailView.swift     Swatch, copy hex, external links
    │   ├── ColorExtensions.swift     Color(hex:) + contrast helper
    │   ├── HistoryView.swift         Root list of saved colors
    │   ├── IdentifyView.swift        Library/camera + tap-to-sample sheet
    │   └── PickableImage.swift       Tap-pickable image with crosshair
    ├── Resources/
    │   └── colornames.json           Bundled meodai dataset (~31k entries)
    └── Assets.xcassets/              AppIcon + AccentColor stubs
```

## Updating the color names dataset

```bash
curl -fsSL -o ios/ColorIdentifier/ColorIdentifier/Resources/colornames.json \
  https://unpkg.com/color-name-list/dist/colornames.json
```

The format is an array of `{ "name": String, "hex": "#RRGGBB" }` objects.
`ColorNameDatabase` parses this once at launch and computes nearest-neighbor
in RGB squared distance per query (linear scan over ~32k entries — sub-ms on
modern devices).

## Notes

- The repo's primary build (Bazel/C++ ONVIF recorder) is unaffected — the iOS
  project lives entirely under `ios/` and is not wired into Bazel.
- Camera and photo-library usage strings are set via `INFOPLIST_KEY_*` build
  settings, so there is no separate `Info.plist` file.
