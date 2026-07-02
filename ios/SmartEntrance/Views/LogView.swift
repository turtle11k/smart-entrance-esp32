import SwiftUI

struct LogView: View {
    @State private var logLines: [String] = []
    @State private var isLoading = false
    @State private var autoRefresh = true

    private let timer = Timer.publish(every: 3, on: .main, in: .common).autoconnect()

    var body: some View {
        List {
            Section {
                Toggle("Автообновление (3 сек)", isOn: $autoRefresh)
                    .tint(.accentColor)
            }

            Section(header:
                HStack {
                    Text("Лог ESP32 (\(logLines.count))")
                    Spacer()
                    if isLoading {
                        ProgressView()
                    }
                }
            ) {
                if logLines.isEmpty {
                    Text("Нет записей")
                        .foregroundColor(.secondary)
                } else {
                    ForEach(Array(logLines.enumerated()), id: \.offset) { _, line in
                        Text(line)
                            .font(.system(.caption, design: .monospaced))
                            .foregroundColor(.primary)
                    }
                }
            }
        }
        .listStyle(.insetGrouped)
        .navigationTitle("Лог ESP32")
        .navigationBarTitleDisplayMode(.large)
        .toolbar {
            ToolbarItem(placement: .navigationBarTrailing) {
                Button("Обновить") { fetchLog() }
            }
        }
        .onAppear { fetchLog() }
        .onReceive(timer) { _ in
            if autoRefresh { fetchLog() }
        }
    }

    private func fetchLog() {
        isLoading = true
        EspApiService.shared.getLog { result in
            isLoading = false
            if case .success(let lines) = result {
                logLines = lines
            }
        }
    }
}

struct LogView_Previews: PreviewProvider {
    static var previews: some View {
        NavigationView {
            LogView()
        }
    }
}
