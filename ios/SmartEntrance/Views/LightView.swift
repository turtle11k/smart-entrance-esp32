import SwiftUI

struct LightView: View {
    @State private var isOn = false
    @State private var brightness: Double = 128
    @State private var colorMode = "cold"
    @State private var autoLight = false
    @State private var autoTimeout = 60
    @State private var status: ConnectionStatus = .connecting

    private let colorModes = [
        ("cold", "Холодный"),
        ("neutral", "Нейтральный"),
        ("warm", "Тёплый")
    ]

    private let timeoutOptions = [
        (30, "30 сек"),
        (60, "1 мин"),
        (120, "2 мин"),
        (300, "5 мин"),
        (600, "10 мин")
    ]

    var body: some View {
        List {
            Section {
                VStack(spacing: 16) {
                    Image(systemName: isOn ? "lightbulb.fill" : "lightbulb")
                        .font(.system(size: 60))
                        .foregroundColor(isOn ? bulbColor : .secondary)
                        .animation(.easeInOut(duration: 0.3), value: isOn)

                    Toggle("Включить освещение", isOn: $isOn)
                        .tint(.accentColor)
                        .disabled(autoLight)
                        .onChange(of: isOn) {
                            sendState()
                        }

                    if autoLight {
                        Text("Управляется датчиком движения")
                            .font(.caption)
                            .foregroundColor(.orange)
                    }
                }
                .padding(.vertical, 8)
            }

            Section(header: Text("Яркость")) {
                VStack(alignment: .leading, spacing: 8) {
                    HStack {
                        Image(systemName: "sun.min")
                            .foregroundColor(.secondary)
                        Slider(
                            value: $brightness,
                            in: 0...255,
                            step: 1
                        ) {
                            Text("Яркость")
                        } onEditingChanged: { editing in
                            if !editing { sendState() }
                        }
                        .tint(.accentColor)
                        .disabled(autoLight)
                        Image(systemName: "sun.max.fill")
                            .foregroundColor(.secondary)
                    }

                    Text("\(Int(brightness)) / 255")
                        .font(.caption)
                        .foregroundColor(.secondary)
                        .frame(maxWidth: .infinity, alignment: .center)
                }
            }

            Section(header: Text("Цветовая температура")) {
                Picker("Режим", selection: $colorMode) {
                    ForEach(colorModes, id: \.0) { mode in
                        Text(mode.1).tag(mode.0)
                    }
                }
                .pickerStyle(.segmented)
                .disabled(autoLight)
                .onChange(of: colorMode) {
                    sendState()
                }
            }

            Section(header: Text("Автоматический режим")) {
                Toggle(isOn: $autoLight) {
                    VStack(alignment: .leading, spacing: 2) {
                        Text("Датчик движения")
                            .font(.body)
                        Text("Свет включается при движении")
                            .font(.caption)
                            .foregroundColor(.secondary)
                    }
                }
                .tint(.accentColor)
                .onChange(of: autoLight) {
                    sendState()
                }

                if autoLight {
                    VStack(alignment: .leading, spacing: 8) {
                        Text("Выключить свет через")
                            .font(.subheadline)

                        Picker("Таймаут", selection: $autoTimeout) {
                            ForEach(timeoutOptions, id: \.0) { option in
                                Text(option.1).tag(option.0)
                            }
                        }
                        .pickerStyle(.segmented)
                        .onChange(of: autoTimeout) {
                            sendTimeout()
                        }
                    }
                    .padding(.vertical, 4)
                }
            }
        }
        .listStyle(.insetGrouped)
        .navigationTitle("Освещение")
        .navigationBarTitleDisplayMode(.large)
        .toolbar {
            ToolbarItem(placement: .navigationBarTrailing) {
                StatusPill(status: status)
            }
        }
        .onAppear { loadStatus() }
    }

    private var bulbColor: Color {
        switch colorMode {
        case "warm": return Color(red: 1.0, green: 0.7, blue: 0.2)
        case "neutral": return Color(red: 1.0, green: 1.0, blue: 0.8)
        default: return Color(red: 0.4, green: 0.6, blue: 1.0)
        }
    }

    private func loadStatus() {
        EspApiService.shared.getLedStatus { result in
            switch result {
            case .success(let data):
                isOn = data.on
                brightness = Double(data.brightness)
                colorMode = data.mode
                autoLight = data.auto
                if let t = data.timeout { autoTimeout = t }
                status = .connected
            case .failure:
                status = .disconnected
            }
        }
    }

    private func sendState() {
        EspApiService.shared.setLed(
            state: isOn,
            brightness: Int(brightness),
            mode: colorMode,
            auto: autoLight
        ) { result in
            if case .success(let data) = result {
                isOn = data.on
                brightness = Double(data.brightness)
                colorMode = data.mode
                autoLight = data.auto
                if let t = data.timeout { autoTimeout = t }
                status = .connected
            }
        }
    }

    private func sendTimeout() {
        EspApiService.shared.setLed(
            timeout: autoTimeout
        ) { result in
            if case .success(let data) = result {
                if let t = data.timeout { autoTimeout = t }
                status = .connected
            }
        }
    }
}

struct LightView_Previews: PreviewProvider {
    static var previews: some View {
        NavigationView {
            LightView()
        }
    }
}
