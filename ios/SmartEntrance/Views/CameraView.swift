import SwiftUI
import WebKit

// MARK: - Camera Screen

struct CameraView: View {
    @State private var status: ConnectionStatus = .connecting
    @State private var refreshID = UUID()

    var body: some View {
        VStack(spacing: 0) {
            // Стрим
            MJPEGWebView(
                streamURL: EspApiService.shared.streamURL,
                status: $status,
                refreshID: refreshID
            )
            .background(Color.black)
            .clipShape(RoundedRectangle(cornerRadius: 16))
            .padding(.horizontal, 20)

            Spacer().frame(height: 20)

            // Кнопка обновить
            Button {
                status = .connecting
                refreshID = UUID()
            } label: {
                Text("Обновить")
                    .font(.body.weight(.medium))
                    .foregroundColor(.white)
                    .frame(maxWidth: .infinity)
                    .frame(height: 50)
                    .background(Color.accentColor)
                    .clipShape(RoundedRectangle(cornerRadius: 14))
            }
            .padding(.horizontal, 20)
            .padding(.bottom, 20)
        }
        .background(Color(.systemGroupedBackground))
        .navigationTitle("Камера подъезда")
        .navigationBarTitleDisplayMode(.large)
        .toolbar {
            ToolbarItem(placement: .navigationBarTrailing) {
                StatusPill(status: status)
            }
        }
        .onAppear {
            checkESP()
        }
    }

    private func checkESP() {
        EspApiService.shared.checkConnection { ok in
            status = ok ? .connected : .disconnected
            if ok { refreshID = UUID() }
        }
    }
}

// MARK: - Статус-пилюля

enum ConnectionStatus {
    case connecting, connected, disconnected

    var text: String {
        switch self {
        case .connecting: return "Подключение..."
        case .connected: return "Подключено"
        case .disconnected: return "Нет подключения"
        }
    }

    var color: Color {
        switch self {
        case .connecting: return .secondary
        case .connected: return .green
        case .disconnected: return .red
        }
    }
}

struct StatusPill: View {
    let status: ConnectionStatus

    var body: some View {
        Text(status.text)
            .font(.caption)
            .foregroundColor(status.color)
            .padding(.horizontal, 12)
            .padding(.vertical, 4)
            .background(
                Capsule()
                    .fill(Color(.systemGray6))
            )
    }
}

// MARK: - MJPEG WebView (UIKit обёртка)

struct MJPEGWebView: UIViewRepresentable {
    let streamURL: String
    @Binding var status: ConnectionStatus
    let refreshID: UUID

    func makeUIView(context: Context) -> WKWebView {
        let config = WKWebViewConfiguration()
        config.allowsInlineMediaPlayback = true

        let webView = WKWebView(frame: .zero, configuration: config)
        webView.isOpaque = false
        webView.backgroundColor = .black
        webView.scrollView.isScrollEnabled = false
        webView.navigationDelegate = context.coordinator
        return webView
    }

    func updateUIView(_ webView: WKWebView, context: Context) {
        // Перезагружаем при изменении refreshID
        if context.coordinator.lastRefreshID != refreshID {
            context.coordinator.lastRefreshID = refreshID
            loadStream(webView)
        }
    }

    private func loadStream(_ webView: WKWebView) {
        let html = """
        <!DOCTYPE html>
        <html><head>
        <meta name="viewport" content="width=device-width,initial-scale=1">
        <style>
        body {
            margin: 0; padding: 0; background: #000;
            display: flex; justify-content: center; align-items: center;
            min-height: 100vh;
        }
        img {
            max-width: 100%; height: auto;
        }
        </style>
        </head><body>
        <img src="\(streamURL)" alt="Камера"
             onerror="document.title='stream_error'"/>
        </body></html>
        """
        webView.loadHTMLString(html, baseURL: URL(string: EspApiService.shared.baseURL))
    }

    func makeCoordinator() -> Coordinator {
        Coordinator(status: $status)
    }

    class Coordinator: NSObject, WKNavigationDelegate {
        @Binding var status: ConnectionStatus
        var lastRefreshID: UUID?

        init(status: Binding<ConnectionStatus>) {
            _status = status
        }

        func webView(_ webView: WKWebView,
                      didFail navigation: WKNavigation!,
                      withError error: Error) {
            status = .disconnected
        }

        func webView(_ webView: WKWebView,
                      didFailProvisionalNavigation navigation: WKNavigation!,
                      withError error: Error) {
            status = .disconnected
        }
    }
}

// MARK: - Preview

struct CameraView_Previews: PreviewProvider {
    static var previews: some View {
        NavigationView {
            CameraView()
        }
    }
}
