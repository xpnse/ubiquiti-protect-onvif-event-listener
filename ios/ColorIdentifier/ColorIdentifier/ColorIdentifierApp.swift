import SwiftUI
import SwiftData

@main
struct ColorIdentifierApp: App {
    var body: some Scene {
        WindowGroup {
            HistoryView()
        }
        .modelContainer(for: ColorEntry.self)
    }
}
