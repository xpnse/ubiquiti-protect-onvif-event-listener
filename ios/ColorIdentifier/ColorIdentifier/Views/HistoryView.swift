import SwiftUI
import SwiftData

struct HistoryView: View {
    @Environment(\.modelContext) private var ctx
    @Query(sort: \ColorEntry.pickedAt, order: .reverse) private var entries: [ColorEntry]
    @State private var showIdentify = false

    var body: some View {
        NavigationStack {
            Group {
                if entries.isEmpty {
                    ContentUnavailableView {
                        Label("No Colors Yet", systemImage: "eyedropper")
                    } description: {
                        Text("Tap the camera button to identify a color from a photo.")
                    } actions: {
                        Button {
                            showIdentify = true
                        } label: {
                            Label("Identify a Color", systemImage: "camera")
                        }
                        .buttonStyle(.borderedProminent)
                    }
                } else {
                    List {
                        ForEach(entries) { entry in
                            NavigationLink(value: entry) {
                                HistoryRow(entry: entry)
                            }
                        }
                        .onDelete(perform: delete)
                    }
                    .listStyle(.plain)
                }
            }
            .navigationTitle("Colors")
            .toolbar {
                ToolbarItem(placement: .primaryAction) {
                    Button {
                        showIdentify = true
                    } label: {
                        Image(systemName: "camera")
                    }
                    .accessibilityLabel("Identify a color")
                }
            }
            .navigationDestination(for: ColorEntry.self) { entry in
                ColorDetailView(entry: entry)
            }
            .sheet(isPresented: $showIdentify) {
                IdentifyView()
            }
        }
    }

    private func delete(at offsets: IndexSet) {
        for i in offsets { ctx.delete(entries[i]) }
    }
}

private struct HistoryRow: View {
    let entry: ColorEntry

    var body: some View {
        HStack(spacing: 12) {
            thumbnail
            VStack(alignment: .leading, spacing: 2) {
                Text(entry.name)
                    .font(.headline)
                    .lineLimit(1)
                Text("#\(entry.hex)")
                    .font(.subheadline.monospaced())
                    .foregroundStyle(.secondary)
            }
            Spacer()
            RoundedRectangle(cornerRadius: 8)
                .fill(Color(hex: entry.hex))
                .frame(width: 32, height: 32)
                .overlay(
                    RoundedRectangle(cornerRadius: 8)
                        .stroke(.secondary.opacity(0.3))
                )
        }
        .padding(.vertical, 4)
    }

    @ViewBuilder
    private var thumbnail: some View {
        if let ui = UIImage(data: entry.thumbnailData) {
            Image(uiImage: ui)
                .resizable()
                .aspectRatio(contentMode: .fill)
                .frame(width: 56, height: 56)
                .clipShape(RoundedRectangle(cornerRadius: 8))
        } else {
            RoundedRectangle(cornerRadius: 8)
                .fill(.quaternary)
                .frame(width: 56, height: 56)
        }
    }
}
