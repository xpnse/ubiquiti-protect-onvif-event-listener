import SwiftUI
import SwiftData

struct ColorDetailView: View {
    let entry: ColorEntry
    @State private var copied = false

    var body: some View {
        ScrollView {
            VStack(spacing: 16) {
                if let ui = UIImage(data: entry.thumbnailData) {
                    ZStack(alignment: .topLeading) {
                        Image(uiImage: ui)
                            .resizable()
                            .aspectRatio(contentMode: .fit)
                        GeometryReader { proxy in
                            let cx = entry.pickX * proxy.size.width
                            let cy = entry.pickY * proxy.size.height
                            Circle()
                                .stroke(Color.white, lineWidth: 2)
                                .frame(width: 18, height: 18)
                                .position(x: cx, y: cy)
                                .shadow(radius: 2)
                        }
                    }
                    .clipShape(RoundedRectangle(cornerRadius: 12))
                    .padding(.horizontal)
                }

                swatchHeader
                linksCard

                Text(entry.pickedAt.formatted(date: .abbreviated, time: .shortened))
                    .font(.footnote)
                    .foregroundStyle(.secondary)
            }
            .padding(.vertical)
        }
        .navigationTitle(entry.name)
        .navigationBarTitleDisplayMode(.inline)
    }

    private var swatchHeader: some View {
        VStack(spacing: 8) {
            RoundedRectangle(cornerRadius: 12)
                .fill(Color(hex: entry.hex))
                .frame(height: 88)
                .overlay(
                    RoundedRectangle(cornerRadius: 12)
                        .stroke(.secondary.opacity(0.3))
                )
                .padding(.horizontal)

            Text(entry.name)
                .font(.title3.bold())
                .multilineTextAlignment(.center)
                .padding(.horizontal)

            Button {
                UIPasteboard.general.string = "#\(entry.hex)"
                withAnimation { copied = true }
                DispatchQueue.main.asyncAfter(deadline: .now() + 1.2) {
                    withAnimation { copied = false }
                }
            } label: {
                Label(copied ? "Copied" : "#\(entry.hex)",
                      systemImage: copied ? "checkmark" : "doc.on.doc")
                    .font(.body.monospaced())
            }
            .buttonStyle(.bordered)
        }
    }

    private var linksCard: some View {
        VStack(spacing: 0) {
            ForEach(Array(ExternalLinks.all.enumerated()), id: \.element.id) { idx, site in
                if let url = site.urlBuilder(entry.hex) {
                    Link(destination: url) {
                        HStack {
                            VStack(alignment: .leading, spacing: 2) {
                                Text(site.title)
                                    .font(.body)
                                    .foregroundStyle(.primary)
                                Text(site.subtitle)
                                    .font(.footnote)
                                    .foregroundStyle(.secondary)
                            }
                            Spacer()
                            Image(systemName: "arrow.up.right.square")
                                .foregroundStyle(.secondary)
                        }
                        .padding()
                        .contentShape(Rectangle())
                    }
                    if idx < ExternalLinks.all.count - 1 {
                        Divider().padding(.leading)
                    }
                }
            }
        }
        .background(Color(.secondarySystemGroupedBackground))
        .clipShape(RoundedRectangle(cornerRadius: 12))
        .padding(.horizontal)
    }
}
