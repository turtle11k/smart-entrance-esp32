import Foundation
import Combine

// MARK: - Модели данных

struct TemperatureData: Decodable {
    let temperature: Double
    let humidity: Double
}

struct AirData: Decodable {
    let raw: Int
    let voltage: Double
    let ppm: Double
    let quality: String
    let baseline: Int?
}

struct MotionData: Decodable {
    let motion: Bool
}

struct LedData: Decodable {
    let on: Bool
    let brightness: Int
    let mode: String
    let auto: Bool
    let timeout: Int?
}

struct WifiStatus: Decodable {
    let mode: String
    let ssid: String
    let ip: String
    let ap_ssid: String
    let rssi: Int
    let saved_ssid: String
}

struct WifiNetwork: Decodable, Identifiable {
    let ssid: String
    let rssi: Int
    let open: Bool
    var id: String { ssid }
}

struct WifiConfigResult: Decodable {
    let success: Bool
    let ssid: String?
    let ip: String?
    let message: String
}

// MARK: - API сервис

class EspApiService: ObservableObject {
    @Published var baseIP: String {
        didSet {
            UserDefaults.standard.set(baseIP, forKey: "esp_ip")
        }
    }

    static let shared = EspApiService()

    // URLSession для запросов к ESP (в локальной сети)
    private let wifiSession: URLSession

    private init() {
        self.baseIP = UserDefaults.standard.string(forKey: "esp_ip")
            ?? "192.168.4.1"

        let config = URLSessionConfiguration.default
        config.waitsForConnectivity = false
        config.timeoutIntervalForRequest = 5
        config.timeoutIntervalForResource = 10
        // НЕ блокируем cellular — iOS сам роутит 192.168.x.x через WiFi
        // если captive portal на ESP отвечает корректно
        self.wifiSession = URLSession(configuration: config)
    }

    // MARK: - URL-ы

    var baseURL: String { "http://\(baseIP)" }
    var streamURL: String { "http://\(baseIP):81/stream" }
    var captureURL: String { "\(baseURL)/capture" }

    // MARK: - Запросы

    func checkConnection(completion: @escaping (Bool) -> Void) {
        guard let url = URL(string: "\(baseURL)/motion") else {
            completion(false)
            return
        }
        var request = URLRequest(url: url, timeoutInterval: 3)
        request.httpMethod = "GET"

        wifiSession.dataTask(with: request) { data, response, error in
            DispatchQueue.main.async {
                if let http = response as? HTTPURLResponse, http.statusCode == 200 {
                    completion(true)
                } else {
                    completion(false)
                }
            }
        }.resume()
    }

    func getTemperature(completion: @escaping (Result<TemperatureData, Error>) -> Void) {
        fetch("\(baseURL)/temperature", completion: completion)
    }

    func getAirQuality(completion: @escaping (Result<AirData, Error>) -> Void) {
        fetch("\(baseURL)/air", completion: completion)
    }

    func getMotion(completion: @escaping (Result<MotionData, Error>) -> Void) {
        fetch("\(baseURL)/motion", completion: completion)
    }

    func getLedStatus(completion: @escaping (Result<LedData, Error>) -> Void) {
        fetch("\(baseURL)/led/status", completion: completion)
    }

    func setLed(
        state: Bool? = nil,
        brightness: Int? = nil,
        mode: String? = nil,
        auto: Bool? = nil,
        timeout: Int? = nil,
        completion: @escaping (Result<LedData, Error>) -> Void
    ) {
        var params: [String] = []
        if let s = state { params.append("state=\(s ? "on" : "off")") }
        if let b = brightness { params.append("brightness=\(b)") }
        if let m = mode { params.append("mode=\(m)") }
        if let a = auto { params.append("auto=\(a ? "on" : "off")") }
        if let t = timeout { params.append("timeout=\(t)") }

        let query = params.joined(separator: "&")
        fetch("\(baseURL)/led?\(query)", completion: completion)
    }

    // MARK: - WiFi управление

    func getWifiStatus(completion: @escaping (Result<WifiStatus, Error>) -> Void) {
        fetch("\(baseURL)/wifi/status", completion: completion)
    }

    func scanWifi(completion: @escaping (Result<[WifiNetwork], Error>) -> Void) {
        scanWifiPoll(attemptsLeft: 6, completion: completion)
    }

    // Внутренний метод с поллингом: отправляет /wifi/scan,
    // если ESP ещё сканирует — ждёт 2 сек и повторяет
    private func scanWifiPoll(attemptsLeft: Int,
                              completion: @escaping (Result<[WifiNetwork], Error>) -> Void) {
        guard attemptsLeft > 0 else {
            completion(.success([]))  // Таймаут — пустой список
            return
        }

        guard let url = URL(string: "\(baseURL)/wifi/scan") else {
            completion(.failure(ApiError.invalidURL))
            return
        }
        var request = URLRequest(url: url, timeoutInterval: 10)
        request.httpMethod = "GET"

        wifiSession.dataTask(with: request) { [weak self] data, _, error in
            DispatchQueue.main.async {
                if let error = error {
                    completion(.failure(error))
                    return
                }
                guard let data = data else {
                    completion(.failure(ApiError.noData))
                    return
                }

                // Пробуем распарсить как массив сетей
                if let networks = try? JSONDecoder().decode([WifiNetwork].self, from: data) {
                    completion(.success(networks))
                    return
                }

                // Если не массив — проверяем {"scanning": true}
                if let json = try? JSONSerialization.jsonObject(with: data) as? [String: Any],
                   let scanning = json["scanning"] as? Bool, scanning {
                    // Ещё сканирует — ждём 2 сек и повторяем
                    DispatchQueue.main.asyncAfter(deadline: .now() + 2) {
                        self?.scanWifiPoll(attemptsLeft: attemptsLeft - 1,
                                          completion: completion)
                    }
                    return
                }

                // Не распознали ответ
                completion(.success([]))
            }
        }.resume()
    }

    func configureWifi(ssid: String, password: String,
                       completion: @escaping (Result<WifiConfigResult, Error>) -> Void) {
        let encoded_ssid = ssid.addingPercentEncoding(withAllowedCharacters: .urlQueryAllowed) ?? ssid
        let encoded_pass = password.addingPercentEncoding(withAllowedCharacters: .urlQueryAllowed) ?? password

        guard let url = URL(string: "\(baseURL)/wifi/config?ssid=\(encoded_ssid)&pass=\(encoded_pass)") else {
            completion(.failure(ApiError.invalidURL))
            return
        }
        var request = URLRequest(url: url, timeoutInterval: 20)
        request.httpMethod = "GET"

        wifiSession.dataTask(with: request) { data, _, error in
            DispatchQueue.main.async {
                if let error = error {
                    completion(.failure(error))
                    return
                }
                guard let data = data else {
                    completion(.failure(ApiError.noData))
                    return
                }
                do {
                    let result = try JSONDecoder().decode(WifiConfigResult.self, from: data)
                    completion(.success(result))
                } catch {
                    completion(.failure(error))
                }
            }
        }.resume()
    }

    func resetWifi(completion: @escaping (Result<WifiConfigResult, Error>) -> Void) {
        fetch("\(baseURL)/wifi/reset", completion: completion)
    }

    // MARK: - Лог ESP32

    func getLog(completion: @escaping (Result<[String], Error>) -> Void) {
        guard let url = URL(string: "\(baseURL)/log") else {
            completion(.failure(ApiError.invalidURL))
            return
        }
        var request = URLRequest(url: url, timeoutInterval: 5)
        request.httpMethod = "GET"

        wifiSession.dataTask(with: request) { data, _, error in
            DispatchQueue.main.async {
                if let error = error {
                    completion(.failure(error))
                    return
                }
                guard let data = data else {
                    completion(.failure(ApiError.noData))
                    return
                }
                if let lines = try? JSONDecoder().decode([String].self, from: data) {
                    completion(.success(lines))
                } else {
                    completion(.success([]))
                }
            }
        }.resume()
    }

    // MARK: - Общий метод запроса

    private func fetch<T: Decodable>(
        _ urlString: String,
        completion: @escaping (Result<T, Error>) -> Void
    ) {
        guard let url = URL(string: urlString) else {
            completion(.failure(ApiError.invalidURL))
            return
        }

        var request = URLRequest(url: url, timeoutInterval: 5)
        request.httpMethod = "GET"

        wifiSession.dataTask(with: request) { data, response, error in
            DispatchQueue.main.async {
                if let error = error {
                    completion(.failure(error))
                    return
                }
                guard let data = data else {
                    completion(.failure(ApiError.noData))
                    return
                }
                do {
                    let decoded = try JSONDecoder().decode(T.self, from: data)
                    completion(.success(decoded))
                } catch {
                    completion(.failure(error))
                }
            }
        }.resume()
    }

    enum ApiError: LocalizedError {
        case invalidURL
        case noData

        var errorDescription: String? {
            switch self {
            case .invalidURL: return "Неверный URL"
            case .noData: return "Нет данных"
            }
        }
    }
}
