import Foundation
import SwiftData

@Model
final class ColorEntry {
    var id: UUID
    var hex: String
    var name: String
    @Attribute(.externalStorage) var thumbnailData: Data
    var pickedAt: Date
    var pickX: Double
    var pickY: Double

    init(hex: String,
         name: String,
         thumbnailData: Data,
         pickX: Double = 0.5,
         pickY: Double = 0.5) {
        self.id = UUID()
        self.hex = hex
        self.name = name
        self.thumbnailData = thumbnailData
        self.pickedAt = Date()
        self.pickX = pickX
        self.pickY = pickY
    }
}
