import SwiftUI
import UIKit

/// Image view that lets the user drag/tap to choose a pixel; reports the sampled
/// color and normalized (0..1) image-space coordinates.
struct PickableImage: View {
    let image: UIImage
    @Binding var normalizedPoint: CGPoint
    let onPick: (UIColor) -> Void

    var body: some View {
        GeometryReader { proxy in
            let rect = aspectFitRect(imageSize: image.size, in: proxy.size)
            ZStack(alignment: .topLeading) {
                Image(uiImage: image)
                    .resizable()
                    .aspectRatio(contentMode: .fit)
                    .frame(width: proxy.size.width, height: proxy.size.height)

                if rect.width > 0,
                   let sampled = ImageColorPicker.color(at: normalizedPoint, in: image) {
                    let cx = rect.minX + normalizedPoint.x * rect.width
                    let cy = rect.minY + normalizedPoint.y * rect.height
                    Crosshair()
                        .stroke(Color(uiColor: sampled.contrastingForeground), lineWidth: 2)
                        .frame(width: 36, height: 36)
                        .position(x: cx, y: cy)
                        .allowsHitTesting(false)
                }
            }
            .contentShape(Rectangle())
            .gesture(
                DragGesture(minimumDistance: 0)
                    .onChanged { value in handle(value.location, in: rect) }
                    .onEnded   { value in handle(value.location, in: rect) }
            )
            .onAppear {
                if let c = ImageColorPicker.color(at: normalizedPoint, in: image) {
                    onPick(c)
                }
            }
        }
    }

    private func handle(_ point: CGPoint, in rect: CGRect) {
        guard rect.width > 0, rect.height > 0 else { return }
        let nx = max(0, min(1, (point.x - rect.minX) / rect.width))
        let ny = max(0, min(1, (point.y - rect.minY) / rect.height))
        normalizedPoint = CGPoint(x: nx, y: ny)
        if let c = ImageColorPicker.color(at: normalizedPoint, in: image) {
            onPick(c)
        }
    }

    private func aspectFitRect(imageSize: CGSize, in container: CGSize) -> CGRect {
        guard imageSize.width > 0, imageSize.height > 0,
              container.width > 0, container.height > 0
        else { return .zero }
        let imgAspect = imageSize.width / imageSize.height
        let containerAspect = container.width / container.height
        let size: CGSize
        if imgAspect > containerAspect {
            size = CGSize(width: container.width, height: container.width / imgAspect)
        } else {
            size = CGSize(width: container.height * imgAspect, height: container.height)
        }
        let origin = CGPoint(
            x: (container.width  - size.width)  / 2,
            y: (container.height - size.height) / 2
        )
        return CGRect(origin: origin, size: size)
    }
}

private struct Crosshair: Shape {
    func path(in rect: CGRect) -> Path {
        var p = Path()
        p.addEllipse(in: rect.insetBy(dx: 2, dy: 2))
        p.move(to: CGPoint(x: rect.midX, y: rect.minY))
        p.addLine(to: CGPoint(x: rect.midX, y: rect.maxY))
        p.move(to: CGPoint(x: rect.minX, y: rect.midY))
        p.addLine(to: CGPoint(x: rect.maxX, y: rect.midY))
        return p
    }
}
