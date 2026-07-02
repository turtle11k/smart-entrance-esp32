package com.example.kursovay;

import android.annotation.SuppressLint;
import android.os.Bundle;
import android.view.View;
import android.webkit.WebChromeClient;
import android.webkit.WebSettings;
import android.webkit.WebView;
import android.webkit.WebViewClient;
import android.widget.Button;
import android.widget.TextView;

import androidx.activity.EdgeToEdge;
import androidx.appcompat.app.AppCompatActivity;
import androidx.core.graphics.Insets;
import androidx.core.view.ViewCompat;
import androidx.core.view.WindowInsetsCompat;

public class Camera extends AppCompatActivity {

    WebView webView;
    TextView tvCameraStatus;
    boolean isStreaming = false;

    @SuppressLint({"MissingInflatedId", "SetJavaScriptEnabled"})
    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        EdgeToEdge.enable(this);
        setContentView(R.layout.activity_camera);
        ViewCompat.setOnApplyWindowInsetsListener(findViewById(R.id.main), (v, insets) -> {
            Insets systemBars = insets.getInsets(WindowInsetsCompat.Type.systemBars());
            v.setPadding(systemBars.left, systemBars.top, systemBars.right, systemBars.bottom);
            return insets;
        });

        webView = findViewById(R.id.webViewCamera);
        tvCameraStatus = findViewById(R.id.tvCameraStatus);
        Button btnRefresh = findViewById(R.id.btnRefresh);

        WebSettings ws = webView.getSettings();
        ws.setJavaScriptEnabled(true);
        ws.setLoadWithOverviewMode(true);
        ws.setUseWideViewPort(true);

        webView.setWebViewClient(new WebViewClient() {
            @Override
            public void onReceivedError(WebView view, int errorCode,
                                        String description, String failingUrl) {
                tvCameraStatus.setText("Нет подключения");
                isStreaming = false;
            }
        });
        webView.setWebChromeClient(new WebChromeClient());

        btnRefresh.setOnClickListener(v -> startStream());
        startStream();
    }

    private void startStream() {
        tvCameraStatus.setText("Подключение...");
        EspApi.checkConnection(new EspApi.Callback() {
            @Override
            public void onResult(String json) {
                tvCameraStatus.setText("Подключено");
                isStreaming = true;
                loadStream();
            }
            @Override
            public void onError(String error) {
                tvCameraStatus.setText("Нет подключения");
                isStreaming = false;
            }
        });
    }

    private void loadStream() {
        String streamUrl = EspApi.getStreamUrl();
        String html = "<!DOCTYPE html><html><head>"
                + "<meta name='viewport' content='width=device-width,initial-scale=1'>"
                + "<style>body{margin:0;padding:0;background:#000;display:flex;"
                + "justify-content:center;align-items:center;min-height:100vh}"
                + "img{max-width:100%;height:auto}</style></head><body>"
                + "<img src='" + streamUrl + "' alt='Камера'/>"
                + "</body></html>";
        webView.loadDataWithBaseURL(EspApi.getBaseUrl(), html, "text/html", "UTF-8", null);
    }

    public void onBackClick(View v) { finish(); }

    @Override
    protected void onPause() {
        super.onPause();
        webView.loadUrl("about:blank");
        isStreaming = false;
    }

    @Override
    protected void onResume() {
        super.onResume();
        if (!isStreaming) startStream();
    }

    @Override
    protected void onDestroy() {
        webView.destroy();
        super.onDestroy();
    }
}