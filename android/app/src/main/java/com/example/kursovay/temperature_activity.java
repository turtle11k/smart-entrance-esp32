package com.example.kursovay;

import android.annotation.SuppressLint;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.view.View;
import android.widget.ArrayAdapter;
import android.widget.ListView;
import android.widget.TextView;

import androidx.activity.EdgeToEdge;
import androidx.appcompat.app.AppCompatActivity;
import androidx.core.graphics.Insets;
import androidx.core.view.ViewCompat;
import androidx.core.view.WindowInsetsCompat;

import org.json.JSONObject;

import java.text.SimpleDateFormat;
import java.util.ArrayList;
import java.util.Date;
import java.util.Locale;

public class temperature_activity extends AppCompatActivity {

    TextView tvTemperature, tvHumidity, tvTempStatus;
    TextView tvAirQuality, tvAirPpm;
    ListView lvHistory;
    ArrayAdapter<String> adapter;
    ArrayList<String> history = new ArrayList<>();

    Handler handler = new Handler(Looper.getMainLooper());
    private static final long REFRESH_INTERVAL = 5000;

    private final Runnable refreshRunnable = new Runnable() {
        @Override
        public void run() {
            fetchAll();
            handler.postDelayed(this, REFRESH_INTERVAL);
        }
    };

    @SuppressLint("MissingInflatedId")
    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        EdgeToEdge.enable(this);
        setContentView(R.layout.activity_temperature);
        ViewCompat.setOnApplyWindowInsetsListener(findViewById(R.id.main), (v, insets) -> {
            Insets systemBars = insets.getInsets(WindowInsetsCompat.Type.systemBars());
            v.setPadding(systemBars.left, systemBars.top, systemBars.right, systemBars.bottom);
            return insets;
        });

        tvTemperature = findViewById(R.id.tvTemperature);
        tvHumidity    = findViewById(R.id.tvHumidity);
        tvTempStatus  = findViewById(R.id.tvTempStatus);
        tvAirQuality  = findViewById(R.id.tvAirQuality);
        tvAirPpm      = findViewById(R.id.tvAirPpm);
        lvHistory     = findViewById(R.id.lvTemperature);

        adapter = new ArrayAdapter<>(this, android.R.layout.simple_list_item_1, history);
        lvHistory.setAdapter(adapter);

        fetchAll();
    }

    @Override
    protected void onResume() {
        super.onResume();
        handler.postDelayed(refreshRunnable, REFRESH_INTERVAL);
    }

    @Override
    protected void onPause() {
        super.onPause();
        handler.removeCallbacks(refreshRunnable);
    }

    private void fetchAll() {
        EspApi.getTemperature(new EspApi.Callback() {
            @Override
            public void onResult(String json) {
                try {
                    JSONObject obj = new JSONObject(json);
                    double temp = obj.getDouble("temperature");
                    double hum = obj.getDouble("humidity");

                    tvTemperature.setText(String.format(Locale.getDefault(), "%.1f °C", temp));
                    tvHumidity.setText(String.format(Locale.getDefault(), "%.0f%%", hum));
                    tvTempStatus.setText("Подключено");

                    String time = new SimpleDateFormat("HH:mm:ss", Locale.getDefault()).format(new Date());
                    history.add(0, time + " — " + String.format(Locale.getDefault(), "%.1f°C, %.0f%%", temp, hum));
                    if (history.size() > 30) history.remove(history.size() - 1);
                    adapter.notifyDataSetChanged();
                } catch (Exception e) {
                    tvTempStatus.setText("Ошибка данных");
                }
            }
            @Override
            public void onError(String error) {
                tvTempStatus.setText("Нет подключения");
            }
        });

        EspApi.getAirQuality(new EspApi.Callback() {
            @Override
            public void onResult(String json) {
                try {
                    JSONObject obj = new JSONObject(json);
                    String quality = obj.getString("quality");
                    double ppm = obj.getDouble("ppm");
                    int raw = obj.getInt("raw");
                    int baseline = obj.optInt("baseline", 0);

                    String qualityRu;
                    int color;
                    switch (quality) {
                        case "good":
                            qualityRu = "Хорошее";
                            color = 0xFF34C759;
                            break;
                        case "moderate":
                            qualityRu = "Умеренное";
                            color = 0xFFFF9500;
                            break;
                        default:
                            qualityRu = "Плохое";
                            color = 0xFFFF3B30;
                    }

                    tvAirQuality.setText(qualityRu);
                    tvAirQuality.setTextColor(color);
                    tvAirPpm.setText(String.format(Locale.getDefault(),
                            "≈ %.0f ppm (сырое: %d, база: %d)", ppm, raw, baseline));
                } catch (Exception ignored) {}
            }
            @Override
            public void onError(String error) {}
        });
    }

    public void onBackClick(View v) { finish(); }
}