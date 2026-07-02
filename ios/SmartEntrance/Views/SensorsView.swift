import SwiftUI

struct SensorsView: View {
    @State private var temperature: Double?
    @State private var humidity: Double?
    @State private var airQuality: String?
    @State private var airPpm: Double?
    @State private var airRaw: Int?
    @State private var airBaseline: Int?
    @State private var status: ConnectionStatus = .connecting
    @State private var history: [String] = []

    private let timer = Timer.publish(every: 5, on: .main, in: .common)
        .autoconnect()

    var body: some View {
        List {
            // MARK: - Температура и влажность
            Section {
                HStack(spacing: 0) {
                    // Температура
                    VStack(spacing: 4) {
                        Text("Температура")
                            .font(.caption)
                            .foregroundColor(.secondary)
                        Text(tempString)
                            .font(.system(size: 36, weight: .bold, design: .rounded))
                            .foregroundColor(.primary)
                    }
                    .frame(maxWidth: .infinity)

                    Divider()

                    // Влажность
                    VStack(spacing: 4) {
                        Text("Влажность")
                            .font(.caption)
                            .foregroundColor(.secondary)
                        Text(humString)
                            .font(.system(size: 36, weight: .bold, design: .rounded))
                            .foregroundColor(.accentColor)
                    }
                    .frame(maxWidth: .infinity)
                }
                .padding(.vertical, 12)
            }

            // MARK: - Качество воздуха
            Section {
                VStack(alignment: .leading, spacing: 8) {
                    Text("Качество воздуха")
                        .font(.caption)
                        .foregroundColor(.secondary)

                    Text(airQualityRu)
                        .font(.system(size: 28, weight: .bold))
                        .foregroundColor(airQualityColor)

                    if let ppm = airPpm, let raw = airRaw {
                        Text("≈ \(Int(ppm)) ppm (сырое: \(raw), база: \(airBaseline ?? 0))")
                            .font(.caption)
                            .foregroundColor(.secondary)
                    }
                }
                .padding(.vertical, 4)
            }

            // MARK: - История
            Section(header: Text("История измерений")) {
                if history.isEmpty {
                    Text("Загрузка...")
                        .foregroundColor(.secondary)
                } else {
                    ForEach(history, id: \.self) { entry in
                        Text(entry)
                            .font(.subheadline)
                    }
                }
            }
        }
        .listStyle(.insetGrouped)
        .navigationTitle("Датчики среды")
        .navigationBarTitleDisplayMode(.large)
        .toolbar {
            ToolbarItem(placement: .navigationBarTrailing) {
                StatusPill(status: status)
            }
        }
        .onAppear { fetchAll() }
        .onReceive(timer) { _ in fetchAll() }
        .refreshable { fetchAll() }
    }

    // MARK: - Форматирование

    private var tempString: String {
        if let t = temperature { return String(format: "%.1f°C", t) }
        return "— °C"
    }

    private var humString: String {
        if let h = humidity { return String(format: "%.0f%%", h) }
        return "— %"
    }

    private var airQualityRu: String {
        switch airQuality {
        case "good": return "Хорошее"
        case "moderate": return "Умеренное"
        case "poor": return "Плохое"
        default: return "—"
        }
    }

    private var airQualityColor: Color {
        switch airQuality {
        case "good": return .green
        case "moderate": return .orange
        case "poor": return .red
        default: return .secondary
        }
    }

    // MARK: - Загрузка данных

    private func fetchAll() {
        let api = EspApiService.shared

        api.getTemperature { result in
            switch result {
            case .success(let data):
                temperature = data.temperature
                humidity = data.humidity
                status = .connected

                let time = DateFormatter.localizedString(
                    from: Date(), dateStyle: .none, timeStyle: .medium)
                let entry = "\(time) — \(String(format: "%.1f°C", data.temperature)), \(String(format: "%.0f%%", data.humidity))"
                history.insert(entry, at: 0)
                if history.count > 20 { history.removeLast() }

            case .failure:
                status = .disconnected
            }
        }

        api.getAirQuality { result in
            if case .success(let data) = result {
                airQuality = data.quality
                airPpm = data.ppm
                airRaw = data.raw
                airBaseline = data.baseline
            }
        }
    }
}

// MARK: - Preview

struct SensorsView_Previews: PreviewProvider {
    static var previews: some View {
        NavigationView {
            SensorsView()
        }
    }
}
