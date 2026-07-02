import SwiftUI

struct ContentView: View {
    @StateObject private var api = EspApiService.shared
    @State private var isConnected = false
    @State private var showIPAlert = false
    @State private var ipInput = ""

    var body: some View {
        NavigationView {
            List {
                // MARK: - Статус
                Section {
                    HStack {
                        Circle()
                            .fill(isConnected ? Color.green : Color.red)
                            .frame(width: 8, height: 8)
                        Text("ESP32: \(api.baseIP)")
                            .font(.subheadline)
                            .foregroundColor(.secondary)
                    }
                }

                // MARK: - Управление
                Section(header: Text("Управление")) {
                    NavigationLink {
                        CameraView()
                    } label: {
                        MenuRow(
                            icon: "К",
                            color: .blue,
                            title: "Камера подъезда"
                        )
                    }

                    NavigationLink {
                        SensorsView()
                    } label: {
                        MenuRow(
                            icon: "Д",
                            color: .green,
                            title: "Датчики среды"
                        )
                    }

                    NavigationLink {
                        LightView()
                    } label: {
                        MenuRow(
                            icon: "О",
                            color: .orange,
                            title: "Управление освещением"
                        )
                    }
                }

                // MARK: - Настройки
                Section(header: Text("Настройки")) {
                    NavigationLink {
                        WifiSettingsView()
                    } label: {
                        MenuRow(
                            icon: "W",
                            color: .blue,
                            title: "WiFi настройки"
                        )
                    }

                    NavigationLink {
                        LogView()
                    } label: {
                        MenuRow(
                            icon: "▶",
                            color: Color(red: 0.3, green: 0.3, blue: 0.3),
                            title: "Логи ESP32"
                        )
                    }

                    Button {
                        ipInput = api.baseIP
                        showIPAlert = true
                    } label: {
                        MenuRow(
                            icon: "IP",
                            color: .gray,
                            title: "Ручной ввод IP"
                        )
                    }
                }
            }
            .listStyle(.insetGrouped)
            .navigationTitle("Умный Подъезд")
            .onAppear { checkConnection() }
            .refreshable { checkConnection() }
            .alert("IP-адрес ESP32", isPresented: $showIPAlert) {
                TextField("192.168.x.x", text: $ipInput)
                    .keyboardType(.decimalPad)
                Button("Сохранить") {
                    if !ipInput.isEmpty {
                        api.baseIP = ipInput
                        checkConnection()
                    }
                }
                Button("Отмена", role: .cancel) {}
            } message: {
                Text("Введите IP-адрес ESP32")
            }
        }
        .navigationViewStyle(.stack)
    }

    private func checkConnection() {
        api.checkConnection { connected in
            isConnected = connected
        }
    }
}

// MARK: - Строка меню

struct MenuRow: View {
    let icon: String
    let color: Color
    let title: String

    var body: some View {
        HStack(spacing: 14) {
            Text(icon)
                .font(.system(size: icon.count > 1 ? 11 : 15,
                              weight: .bold))
                .foregroundColor(.white)
                .frame(width: 30, height: 30)
                .background(color)
                .clipShape(RoundedRectangle(cornerRadius: 7))

            Text(title)
                .font(.body)
                .foregroundColor(.primary)
        }
    }
}

// MARK: - Preview

struct ContentView_Previews: PreviewProvider {
    static var previews: some View {
        ContentView()
    }
}
