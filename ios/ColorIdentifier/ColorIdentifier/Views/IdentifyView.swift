import SwiftUI
import SwiftData
import PhotosUI

struct IdentifyView: View {
    @Environment(\.dismiss) private var dismiss
    @Environment(\.modelContext) private var ctx

    @State private var image: UIImage?
    @State private var pickedColor: UIColor?
    @State private var pickedHex: String = ""
    @State private var pickedName: String = ""
    @State private var pickedNorm: CGPoint = .init(x: 0.5, y: 0.5)

    @State private var photoItem: PhotosPickerItem?
    @State private var showCamera = false

    var body: some View {
        NavigationStack {
            VStack(spacing: 0) {
                imageArea
                bottomBar
            }
            .navigationTitle("Identify Color")
            .navigationBarTitleDisplayMode(.inline)
            .toolbar {
                ToolbarItem(placement: .cancellationAction) {
                    Button("Cancel") { dismiss() }
                }
                ToolbarItem(placement: .confirmationAction) {
                    Button("Save") { save() }
                        .disabled(image == nil || pickedHex.isEmpty)
                }
            }
            .sheet(isPresented: $showCamera) {
                CameraPicker { ui in
                    if let ui {
                        image = ui.normalized()
                        resetPick()
                    }
                }
                .ignoresSafeArea()
            }
            .onChange(of: photoItem) { _, item in
                guard let item else { return }
                Task { await load(item) }
            }
        }
    }

    @ViewBuilder
    private var imageArea: some View {
        if let image {
            PickableImage(image: image, normalizedPoint: $pickedNorm) { uiColor in
                pickedColor = uiColor
                let hex = ImageColorPicker.hex(uiColor)
                pickedHex = hex
                pickedName = ColorNameDatabase.shared.name(forHex: hex)
            }
            .background(Color.black.opacity(0.05))
            .frame(maxWidth: .infinity, maxHeight: .infinity)
        } else {
            ContentUnavailableView {
                Label("Choose a Photo", systemImage: "photo.on.rectangle.angled")
            } description: {
                Text("Pick from your library or take a new photo, then tap anywhere on the image to sample a color.")
            }
            .frame(maxWidth: .infinity, maxHeight: .infinity)
        }
    }

    @ViewBuilder
    private var bottomBar: some View {
        VStack(spacing: 12) {
            if image != nil {
                if !pickedHex.isEmpty, let pickedColor {
                    HStack(spacing: 12) {
                        RoundedRectangle(cornerRadius: 10)
                            .fill(Color(uiColor: pickedColor))
                            .frame(width: 44, height: 44)
                            .overlay(
                                RoundedRectangle(cornerRadius: 10)
                                    .stroke(.secondary.opacity(0.3))
                            )
                        VStack(alignment: .leading, spacing: 2) {
                            Text(pickedName)
                                .font(.headline)
                                .lineLimit(1)
                            Text("#\(pickedHex)")
                                .font(.subheadline.monospaced())
                                .foregroundStyle(.secondary)
                        }
                        Spacer()
                    }
                    .padding(.horizontal)
                } else {
                    Text("Tap anywhere on the image to pick a color.")
                        .font(.footnote)
                        .foregroundStyle(.secondary)
                }
            }

            HStack(spacing: 12) {
                PhotosPicker(selection: $photoItem, matching: .images) {
                    Label("Library", systemImage: "photo")
                        .frame(maxWidth: .infinity)
                }
                .buttonStyle(.bordered)

                Button {
                    showCamera = true
                } label: {
                    Label("Camera", systemImage: "camera")
                        .frame(maxWidth: .infinity)
                }
                .buttonStyle(.bordered)
            }
            .padding(.horizontal)
            .padding(.bottom)
        }
        .padding(.top, 8)
        .background(.bar)
    }

    private func load(_ item: PhotosPickerItem) async {
        if let data = try? await item.loadTransferable(type: Data.self),
           let ui = UIImage(data: data) {
            await MainActor.run {
                image = ui.normalized()
                resetPick()
            }
        }
    }

    private func resetPick() {
        pickedColor = nil
        pickedHex = ""
        pickedName = ""
        pickedNorm = CGPoint(x: 0.5, y: 0.5)
    }

    private func save() {
        guard let image, !pickedHex.isEmpty else { return }
        let thumb = image.thumbnailJPEG(maxDimension: 720, quality: 0.7) ?? Data()
        let entry = ColorEntry(
            hex: pickedHex,
            name: pickedName,
            thumbnailData: thumb,
            pickX: pickedNorm.x,
            pickY: pickedNorm.y
        )
        ctx.insert(entry)
        dismiss()
    }
}
