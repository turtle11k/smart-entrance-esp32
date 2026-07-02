import SwiftUI

struct WifiSettingsView: View {
    @State private var wifiStatus: WifiStatus?
    @State private var networks: [WifiNetwork] = []
    @State private var isScanning = false
    @State private var isConnecting = false
    @State private var selectedSSID = ""
    @State private var password = ""
    @State private var showPasswordSheet = false
    @State private var resultMessage = ""
    @State private var showResult = false
    @State private var resultSuccess = false

    var body: some View {
        List {
            // MARK: - Текущий статус
            Section(header: Text("Текущее подключение")) {
                if let status = wifiStatus {
                    HStack {
                        Text("Режим")
                        Spacer()
                        Text(status.mode == "ap" ? "Точка доступа" : "Роутер")
                            .foregroundColor(.secondary)
                    }
                    HStack {
                        Text("Сеть")
                        Spacer()
                        Text(status.ssid)
                            .foregroundColor(.secondary)
                    }
                    HStack {
                        Text("IP")
                        Spacer()
                        Text(status.ip)
                            .foregroundColor(.secondary)
                            .font(.system(.body, design: .monospaced))
                    }
                    if status.mode == "sta" {
                        HStack {
                            Text("Сигнал")
                            Spacer()
                            Text(rssiDescription(status.rssi))
                                .foregroundColor(rssiColor(status.rssi))
                        }
                    }
                } else {
                    HStack {
                        ProgressView()
                            .padding(.trailing, 8)
                        Text("Загрузка...")
                            .foregroundColor(.secondary)
                    }
                }
            }

            // MARK: - Доступные сети
            Section(header:
                HStack {
                    Text("Доступные WiFi сети")
                    Spacer()
                    if isScanning {
                        ProgressView()
                    } else {
                        Button("Обновить") { scanNetworks() }
                            .font(.caption)
                    }
                }
            ) {
                if networks.isEmpty && !isScanning {
                    Text("Нажмите «Обновить» для поиска сетей")
                        .foregroundColor(.secondary)
                } else {
                    ForEach(networks) { net in
                        Button {
                            selectedSSID = net.ssid
                            password = ""
                            if net.open {
                                connectToNetwork()
                            } else {
                                showPasswordSheet = true
                            }
                        } label: {
                            HStack {
                                Image(systemName: wifiIcon(net.rssi))
                                    .foregroundColor(.accentColor)
                                    .frame(width: 24)

                                Text(net.ssid)
                                    .foregroundColor(.primary)

                                Spacer()

                                if !net.open {
                                    Image(systemName: "lock.fill")
                                        .font(.caption)
                                        .foregroundColor(.secondary)
                                }

                                Text("\(net.rssi) dBm")
                                    .font(.caption)
                                    .foregroundColor(.secondary)
                            }
                        }
                        .disabled(isConnecting)
                    }
                }
            }

            // MARK: - Сброс
            if wifiStatus?.mode == "sta" {
                Section {
                    Button(role: .destructive) {
                        resetWifi()
                    } label: {
                        HStack {
                            Spacer()
                            if isConnecting {
                                ProgressView()
                                    .padding(.trailing, 8)
                            }
                            Text("Забыть сеть и вернуться в AP")
                            Spacer()
                        }
                    }
                    .disabled(isConnecting)
                }
            }

            // MARK: - Подсказка
            Section {
                VStack(alignment: .leading, spacing: 8) {
                    Label("Как это работает", systemImage: "info.circle")
                        .font(.subheadline.bold())
                    Text("ESP32 всегда создаёт WiFi «SmartEntrance». Подключитесь к ней для настройки.\n\nВыберите роутер из списка — ESP подключится к нему и получит новый IP. Приложение обновит IP автоматически.")
                        .font(.caption)
                        .foregroundColor(.secondary)
                }
            }
        }
        .listStyle(.insetGrouped)
        .navigationTitle("WiFi настройки")
        .navigationBarTitleDisplayMode(.large)
        .onAppear {
            loadStatus()
            scanNetworks()
        }
        .sheet(isPresented: $showPasswordSheet) {
            passwordSheet
        }
        .alert(resultSuccess ? "Успешно" : "Ошибка",
               isPresented: $showResult) {
            Button("OK") {
                if resultSuccess {
                    loadStatus()
                }
            }
        } message: {
            Text(resultMessage)
        }
    }

    // MARK: - Ввод пароля

    private var passwordSheet: some View {
        NavigationView {
            Form {
                Section(header: Text("Подключение к «\(selectedSSID)»")) {
                    SecureField("Пароль WiFi", text: $password)
                        .textContentType(.password)
                }

                Section {
                    Button {
                        showPasswordSheet = false
                        connectToNetwork()
                    } label: {
                        HStack {
                            Spacer()
                            if isConnecting {
                                ProgressView()
                                    .padding(.trailing, 8)
                            }
                            Text("Подключить")
                                .fontWeight(.semibold)
                            Spacer()
                        }
                    }
                    .disabled(password.isEmpty || isConnecting)
                }
            }
            .navigationTitle("Пароль WiFi")
            .navigationBarTitleDisplayMode(.inline)
            .toolbar {
                ToolbarItem(placement: .cancellationAction) {
                    Button("Отмена") { showPasswordSheet = false }
                }
            }
        }
    }

    // MARK: - Действия

    private func loadStatus() {
        EspApiService.shared.getWifiStatus { result in
            if case .success(let status) = result {
                wifiStatus = status
            }
        }
    }

    private func scanNetworks() {
        isScanning = true
        EspApiService.shared.scanWifi { result in
            isScanning = false
            if case .success(let nets) = result {
                // Убираем дубликаты и пустые, сортируем по сигналу
                var seen = Set<String>()
                networks = nets
                    .filter { !$0.ssid.isEmpty && seen.insert($0.ssid).inserted }
                    .sorted { $0.rssi > $1.rssi }
            }
        }
    }

    private func connectToNetwork() {
        isConnecting = true
        EspApiService.shared.configureWifi(
            ssid: selectedSSID,
            password: password
        ) { result in
            isConnecting = false
            switch result {
            case .success(let res):
                resultSuccess = res.success
                resultMessage = res.message
                if res.success, let newIP = res.ip {
                    // Автоматически обновляем IP в приложении
                    EspApiService.shared.baseIP = newIP
                    resultMessage += "\n\nНовый IP: \(newIP)\nПодключите iPhone к сети «\(selectedSSID)» и приложение найдёт ESP автоматически."
                }
            case .failure(let error):
                resultSuccess = false
                // Timeout может означать что ESP перезагрузился (успешно)
                if (error as NSError).code == NSURLErrorTimedOut {
                    resultSuccess = true
                    resultMessage = "ESP перезагружается...\nПодключите iPhone к сети «\(selectedSSID)» и откройте приложение."
                } else {
                    resultMessage = error.localizedDescription
                }
            }
            showResult = true
        }
    }

    private func resetWifi() {
        isConnecting = true
        EspApiService.shared.resetWifi { result in
            isConnecting = false
            resultSuccess = true
            resultMessage = "WiFi сброшен. ESP перезагружается в режим AP.\nПодключитесь к «SmartEntrance»."
            EspApiService.shared.baseIP = "192.168.4.1"
            showResult = true
        }
    }

    // MARK: - Хелперы

    private func wifiIcon(_ rssi: Int) -> String {
        if rssi > -50 { return "wifi" }
        if rssi > -70 { return "wifi" }
        return "wifi.exclamationmark"
    }

    private func rssiDescription(_ rssi: Int) -> String {
        if rssi > -50 { return "Отличный (\(rssi))" }
        if rssi > -70 { return "Хороший (\(rssi))" }
        if rssi > -85 { return "Слабый (\(rssi))" }
        return "Очень слабый (\(rssi))"
    }

    private func rssiColor(_ rssi: Int) -> Color {
        if rssi > -50 { return .green }
        if rssi > -70 { return .orange }
        return .red
    }
}

struct WifiSettingsView_Previews: PreviewProvider {
    static var previews: some View {
        NavigationView {
            WifiSettingsView()
        }
    }
}
