package com.example.kursovay;

import android.annotation.SuppressLint;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.view.View;
import android.widget.ArrayAdapter;
import android.widget.Button;
import android.widget.EditText;
import android.widget.ListView;
import android.widget.ProgressBar;
import android.widget.TextView;
import android.widget.Toast;

import androidx.activity.EdgeToEdge;
import androidx.appcompat.app.AlertDialog;
import androidx.appcompat.app.AppCompatActivity;
import androidx.core.graphics.Insets;
import androidx.core.view.ViewCompat;
import androidx.core.view.WindowInsetsCompat;

import org.json.JSONArray;
import org.json.JSONObject;

import java.util.ArrayList;

public class WifiSettingsActivity extends AppCompatActivity {

    TextView tvWifiMode, tvWifiSsid, tvWifiIp, tvWifiRssi;
    ListView lvNetworks;
    Button btnScan, btnReset;
    ProgressBar progressScan;

    ArrayList<String> networkNames = new ArrayList<>();
    ArrayList<JSONObject> networkData = new ArrayList<>();
    ArrayAdapter<String> adapter;

    int pollAttempts = 0;
    Handler handler = new Handler(Looper.getMainLooper());

    @SuppressLint("MissingInflatedId")
    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        EdgeToEdge.enable(this);
        setContentView(R.layout.activity_wifi_settings);
        ViewCompat.setOnApplyWindowInsetsListener(findViewById(R.id.main), (v, insets) -> {
            Insets systemBars = insets.getInsets(WindowInsetsCompat.Type.systemBars());
            v.setPadding(systemBars.left, systemBars.top, systemBars.right, systemBars.bottom);
            return insets;
        });

        tvWifiMode = findViewById(R.id.tvWifiMode);
        tvWifiSsid = findViewById(R.id.tvWifiSsid);
        tvWifiIp   = findViewById(R.id.tvWifiIp);
        tvWifiRssi = findViewById(R.id.tvWifiRssi);
        lvNetworks = findViewById(R.id.lvNetworks);
        btnScan    = findViewById(R.id.btnScan);
        btnReset   = findViewById(R.id.btnReset);
        progressScan = findViewById(R.id.progressScan);

        adapter = new ArrayAdapter<>(this, android.R.layout.simple_list_item_1, networkNames);
        lvNetworks.setAdapter(adapter);

        btnScan.setOnClickListener(v -> startScan());
        btnReset.setOnClickListener(v -> resetWifi());

        lvNetworks.setOnItemClickListener((parent, view, position, id) -> {
            if (position < networkData.size()) {
                JSONObject net = networkData.get(position);
                String ssid = net.optString("ssid");
                boolean open = net.optBoolean("open", false);
                if (open) {
                    connectToNetwork(ssid, "");
                } else {
                    showPasswordDialog(ssid);
                }
            }
        });

        loadStatus();
    }

    private void loadStatus() {
        EspApi.getWifiStatus(new EspApi.Callback() {
            @Override
            public void onResult(String json) {
                try {
                    JSONObject obj = new JSONObject(json);
                    String mode = obj.getString("mode");
                    tvWifiMode.setText(mode.equals("ap") ? "Точка доступа" : "Роутер");
                    tvWifiSsid.setText(obj.getString("ssid"));
                    tvWifiIp.setText(obj.getString("ip"));
                    int rssi = obj.optInt("rssi", 0);
                    tvWifiRssi.setText(rssi == 0 ? "—" : rssi + " dBm");
                    btnReset.setVisibility(mode.equals("sta") ? View.VISIBLE : View.GONE);
                } catch (Exception ignored) {}
            }
            @Override
            public void onError(String error) {
                tvWifiMode.setText("Нет подключения");
            }
        });
    }

    private void startScan() {
        progressScan.setVisibility(View.VISIBLE);
        btnScan.setEnabled(false);
        pollAttempts = 0;
        pollScan();
    }

    private void pollScan() {
        EspApi.scanWifi(new EspApi.Callback() {
            @Override
            public void onResult(String json) {
                try {
                    if (json.startsWith("[")) {
                        JSONArray arr = new JSONArray(json);
                        networkNames.clear();
                        networkData.clear();
                        for (int i = 0; i < arr.length(); i++) {
                            JSONObject net = arr.getJSONObject(i);
                            String ssid = net.getString("ssid");
                            int rssi = net.getInt("rssi");
                            boolean open = net.optBoolean("open", false);
                            networkNames.add(ssid + "  (" + rssi + " dBm)" + (open ? "" : " 🔒"));
                            networkData.add(net);
                        }
                        adapter.notifyDataSetChanged();
                        progressScan.setVisibility(View.GONE);
                        btnScan.setEnabled(true);
                    } else {
                        pollAttempts++;
                        if (pollAttempts < 6) {
                            handler.postDelayed(() -> pollScan(), 2000);
                        } else {
                            progressScan.setVisibility(View.GONE);
                            btnScan.setEnabled(true);
                            Toast.makeText(WifiSettingsActivity.this,
                                    "Таймаут сканирования", Toast.LENGTH_SHORT).show();
                        }
                    }
                } catch (Exception e) {
                    progressScan.setVisibility(View.GONE);
                    btnScan.setEnabled(true);
                }
            }
            @Override
            public void onError(String error) {
                progressScan.setVisibility(View.GONE);
                btnScan.setEnabled(true);
                Toast.makeText(WifiSettingsActivity.this,
                        "Ошибка: " + error, Toast.LENGTH_SHORT).show();
            }
        });
    }

    private void showPasswordDialog(String ssid) {
        AlertDialog.Builder builder = new AlertDialog.Builder(this);
        builder.setTitle("Подключение к «" + ssid + "»");
        final EditText input = new EditText(this);
        input.setHint("Пароль WiFi");
        builder.setView(input);
        builder.setPositiveButton("Подключить", (d, w) -> {
            String pass = input.getText().toString();
            connectToNetwork(ssid, pass);
        });
        builder.setNegativeButton("Отмена", null);
        builder.show();
    }

    private void connectToNetwork(String ssid, String pass) {
        progressScan.setVisibility(View.VISIBLE);
        Toast.makeText(this, "Подключение к " + ssid + "...", Toast.LENGTH_LONG).show();

        EspApi.configWifi(ssid, pass, new EspApi.Callback() {
            @Override
            public void onResult(String json) {
                progressScan.setVisibility(View.GONE);
                try {
                    JSONObject obj = new JSONObject(json);
                    if (obj.optBoolean("success", false)) {
                        String newIp = obj.optString("ip", "");
                        if (!newIp.isEmpty()) {
                            EspApi.saveIp(WifiSettingsActivity.this, newIp);
                        }
                        new AlertDialog.Builder(WifiSettingsActivity.this)
                                .setTitle("Успешно!")
                                .setMessage("ESP подключён к «" + ssid + "»\nНовый IP: " + newIp
                                        + "\n\nПодключите телефон к той же сети.")
                                .setPositiveButton("OK", null).show();
                    } else {
                        Toast.makeText(WifiSettingsActivity.this,
                                "Не удалось подключиться", Toast.LENGTH_LONG).show();
                    }
                } catch (Exception ignored) {}
            }
            @Override
            public void onError(String error) {
                progressScan.setVisibility(View.GONE);
                if (error.contains("timeout") || error.contains("Timeout")) {
                    new AlertDialog.Builder(WifiSettingsActivity.this)
                            .setTitle("ESP перезагружается")
                            .setMessage("Подключите телефон к сети «" + ssid + "» и откройте приложение.")
                            .setPositiveButton("OK", null).show();
                } else {
                    Toast.makeText(WifiSettingsActivity.this,
                            "Ошибка: " + error, Toast.LENGTH_SHORT).show();
                }
            }
        });
    }

    private void resetWifi() {
        new AlertDialog.Builder(this)
                .setTitle("Сбросить WiFi?")
                .setMessage("ESP забудет сеть и перезагрузится в режим точки доступа.")
                .setPositiveButton("Сбросить", (d, w) -> {
                    EspApi.resetWifi(new EspApi.Callback() {
                        @Override
                        public void onResult(String json) {
                            EspApi.saveIp(WifiSettingsActivity.this, "192.168.4.1");
                            Toast.makeText(WifiSettingsActivity.this,
                                    "WiFi сброшен. Подключитесь к SmartEntrance.", Toast.LENGTH_LONG).show();
                        }
                        @Override
                        public void onError(String error) {
                            EspApi.saveIp(WifiSettingsActivity.this, "192.168.4.1");
                            Toast.makeText(WifiSettingsActivity.this,
                                    "ESP перезагружается...", Toast.LENGTH_LONG).show();
                        }
                    });
                })
                .setNegativeButton("Отмена", null).show();
    }

    public void onBackClick(View v) { finish(); }
}