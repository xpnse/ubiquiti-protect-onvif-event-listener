import Foundation

struct NamedColor: Decodable {
    let name: String
    let hex: String
}

final class ColorNameDatabase {
    static let shared = ColorNameDatabase()

    private struct Entry {
        let r: UInt8
        let g: UInt8
        let b: UInt8
        let name: String
    }

    private let entries: [Entry]

    private init() {
        guard
            let url = Bundle.main.url(forResource: "colornames", withExtension: "json"),
            let data = try? Data(contentsOf: url),
            let decoded = try? JSONDecoder().decode([NamedColor].self, from: data)
        else {
            self.entries = []
            return
        }
        self.entries = decoded.compactMap { c in
            guard let rgb = Self.parseHex(c.hex) else { return nil }
            return Entry(r: rgb.r, g: rgb.g, b: rgb.b, name: c.name)
        }
    }

    func name(forHex hex: String) -> String {
        guard let target = Self.parseHex(hex) else { return "Unknown" }
        var bestName = "Unknown"
        var bestDist = Int.max
        for e in entries {
            let dr = Int(e.r) - Int(target.r)
            let dg = Int(e.g) - Int(target.g)
            let db = Int(e.b) - Int(target.b)
            let d = dr * dr + dg * dg + db * db
            if d < bestDist {
                bestDist = d
                bestName = e.name
                if d == 0 { break }
            }
        }
        return bestName
    }

    static func parseHex(_ s: String) -> (r: UInt8, g: UInt8, b: UInt8)? {
        var cleaned = s.uppercased()
        if cleaned.hasPrefix("#") { cleaned.removeFirst() }
        guard cleaned.count == 6, let v = UInt32(cleaned, radix: 16) else { return nil }
        return (UInt8((v >> 16) & 0xFF), UInt8((v >> 8) & 0xFF), UInt8(v & 0xFF))
    }
}
