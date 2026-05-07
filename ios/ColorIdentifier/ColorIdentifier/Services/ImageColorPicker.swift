import UIKit
import CoreGraphics

enum ImageColorPicker {
    /// Sample the pixel at `normalized` coordinates (0..1, top-left origin) of `image`.
    /// `image` should already be orientation-normalized via `UIImage.normalized()`.
    static func color(at normalized: CGPoint, in image: UIImage) -> UIColor? {
        guard let cg = image.cgImage else { return nil }
        let w = cg.width, h = cg.height
        let x = max(0, min(w - 1, Int((normalized.x * CGFloat(w)).rounded())))
        let y = max(0, min(h - 1, Int((normalized.y * CGFloat(h)).rounded())))

        var pixel: [UInt8] = [0, 0, 0, 0]
        let cs = CGColorSpaceCreateDeviceRGB()
        let bitmapInfo = CGImageAlphaInfo.premultipliedLast.rawValue
        guard let ctx = CGContext(
            data: &pixel,
            width: 1, height: 1,
            bitsPerComponent: 8, bytesPerRow: 4,
            space: cs, bitmapInfo: bitmapInfo
        ) else { return nil }

        // Map the requested pixel of the source image into our 1x1 destination.
        ctx.translateBy(x: -CGFloat(x), y: CGFloat(y) - CGFloat(h) + 1)
        ctx.draw(cg, in: CGRect(x: 0, y: 0, width: w, height: h))

        let r = CGFloat(pixel[0]) / 255.0
        let g = CGFloat(pixel[1]) / 255.0
        let b = CGFloat(pixel[2]) / 255.0
        return UIColor(red: r, green: g, blue: b, alpha: 1)
    }

    static func hex(_ color: UIColor) -> String {
        var r: CGFloat = 0, g: CGFloat = 0, b: CGFloat = 0, a: CGFloat = 0
        color.getRed(&r, green: &g, blue: &b, alpha: &a)
        let R = Int((max(0, min(1, r)) * 255).rounded())
        let G = Int((max(0, min(1, g)) * 255).rounded())
        let B = Int((max(0, min(1, b)) * 255).rounded())
        return String(format: "%02X%02X%02X", R, G, B)
    }
}

extension UIImage {
    /// Re-render to a CGImage with `.up` orientation so pixel sampling matches what's drawn.
    func normalized() -> UIImage {
        if imageOrientation == .up { return self }
        let format = UIGraphicsImageRendererFormat.default()
        format.scale = scale
        let renderer = UIGraphicsImageRenderer(size: size, format: format)
        return renderer.image { _ in
            self.draw(in: CGRect(origin: .zero, size: size))
        }
    }

    func thumbnailJPEG(maxDimension: CGFloat, quality: CGFloat) -> Data? {
        let longest = max(size.width, size.height)
        let factor = longest > maxDimension ? maxDimension / longest : 1.0
        let target = CGSize(width: size.width * factor, height: size.height * factor)
        let format = UIGraphicsImageRendererFormat.default()
        format.scale = 1
        let renderer = UIGraphicsImageRenderer(size: target, format: format)
        let img = renderer.image { _ in
            self.draw(in: CGRect(origin: .zero, size: target))
        }
        return img.jpegData(compressionQuality: quality)
    }
}
