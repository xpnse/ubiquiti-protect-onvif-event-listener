import Foundation

enum ExternalLinks {
    struct Site: Identifiable {
        let id: String
        let title: String
        let subtitle: String
        let urlBuilder: (String) -> URL?
    }

    static let all: [Site] = [
        Site(id: "filamentcolors",
             title: "FilamentColors.xyz",
             subtitle: "Match to 3D-printer filaments",
             urlBuilder: filamentColors),
        Site(id: "polymaker",
             title: "Polymaker",
             subtitle: "Polymaker filament matcher",
             urlBuilder: polymaker),
        Site(id: "filamentprofiles",
             title: "3DFilamentProfiles",
             subtitle: "Search filaments by hex",
             urlBuilder: filamentProfiles),
        Site(id: "colorkit",
             title: "Colorkit",
             subtitle: "Palette tools and shades",
             urlBuilder: colorkit),
        Site(id: "colorhexa",
             title: "ColorHexa",
             subtitle: "Conversions and color math",
             urlBuilder: colorhexa),
    ]

    static func filamentColors(_ hex: String) -> URL? {
        URL(string: "https://filamentcolors.xyz/library/?f=\(canon(hex).lowercased())")
    }

    static func polymaker(_ hex: String) -> URL? {
        // Opaque comma-separated material IDs supplied by the user; URL-encoded by URLComponents.
        let materialIds = [
            "npg1q9exq47wqtzxm2v9uoei",
            "qerhffhscokyws5kxmrd95lg",
            "lzarsamn72jicpnd1zp3ueei",
            "r5ycodoja8b3wng2dpkmo90a",
            "v52837b7hp7xrewglgmdgab4",
            "yyubg365igv0pbbq4cvpyjai",
        ].joined(separator: ",")
        var comps = URLComponents(string: "https://app.polymaker.com/")
        comps?.queryItems = [
            URLQueryItem(name: "c", value: canon(hex).lowercased()),
            URLQueryItem(name: "m", value: materialIds),
        ]
        return comps?.url
    }

    static func filamentProfiles(_ hex: String) -> URL? {
        URL(string: "https://3dfilamentprofiles.com/filaments/all?q=\(canon(hex).uppercased())")
    }

    static func colorkit(_ hex: String) -> URL? {
        URL(string: "https://colorkit.co/color/\(canon(hex).lowercased())/")
    }

    static func colorhexa(_ hex: String) -> URL? {
        URL(string: "https://www.colorhexa.com/\(canon(hex).lowercased())")
    }

    private static func canon(_ hex: String) -> String {
        var s = hex
        if s.hasPrefix("#") { s.removeFirst() }
        return s
    }
}
