package com.example.kursovay;

import android.content.Intent;
import android.os.Bundle;
import android.view.View;
import android.widget.EditText;
import android.widget.TextView;
import android.widget.Toast;

import androidx.activity.EdgeToEdge;
import androidx.appcompat.app.AlertDialog;
import androidx.appcompat.app.AppCompatActivity;
import androidx.core.graphics.Insets;
import androidx.core.view.ViewCompat;
import androidx.core.view.WindowInsetsCompat;
import androidx.swiperefreshlayout.widget.SwipeRefreshLayout;

public class MainActivity extends AppCompatActivity {

    TextView tvEspStatus;
    SwipeRefreshLayout swipeRefresh;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        EdgeToEdge.enable(this);
        setContentView(R.layout.activity_main);
        ViewCompat.setOnApplyWindowInsetsListener(findViewById(R.id.main), (v, insets) -> {
            Insets systemBars = insets.getInsets(WindowInsetsCompat.Type.systemBars());
            v.setPadding(systemBars.left, systemBars.top, systemBars.right, systemBars.bottom);
            return insets;
        });

        tvEspStatus = findViewById(R.id.tvEspStatus);
        swipeRefresh = findViewById(R.id.swipeRefresh);
        swipeRefresh.setColorSchemeResources(R.color.accent);
        swipeRefresh.setOnRefreshListener(this::checkConnection);

        EspApi.init(this);
        checkConnection();
    }

    @Override
    protected void onResume() {
        super.onResume();
        checkConnection();
    }

    private void checkConnection() {
        tvEspStatus.setText("ESP32: " + EspApi.getBaseUrl().replace("http://", ""));
        EspApi.checkConnection(new EspApi.Callback() {
            @Override
            public void onResult(String json) {
                tvEspStatus.setText("ESP32: Подключено (" +
                        EspApi.getBaseUrl().replace("http://", "") + ")");
                if (swipeRefresh != null) swipeRefresh.setRefreshing(false);
            }
            @Override
            public void onError(String error) {
                tvEspStatus.setText("ESP32: Нет подключения");
                if (swipeRefresh != null) swipeRefresh.setRefreshing(false);
            }
        });
    }

    public void showcamera(View v) { startActivity(new Intent(this, Camera.class)); }
    public void showtemperature(View v) { startActivity(new Intent(this, temperature_activity.class)); }
    public void showlight(View v) { startActivity(new Intent(this, Light.class)); }
    public void showwifi(View v) { startActivity(new Intent(this, WifiSettingsActivity.class)); }
    public void showlog(View v) { startActivity(new Intent(this, LogActivity.class)); }

    public void showIpDialog(View view) {
        AlertDialog.Builder builder = new AlertDialog.Builder(this);
        builder.setTitle("IP-адрес ESP32");
        final EditText input = new EditText(this);
        String currentIp = EspApi.getBaseUrl().replace("http://", "");
        input.setText(currentIp);
        input.setSelection(currentIp.length());
        builder.setView(input);
        builder.setPositiveButton("Сохранить", (dialog, which) -> {
            String ip = input.getText().toString().trim();
            if (!ip.isEmpty()) {
                EspApi.saveIp(this, ip);
                checkConnection();
                Toast.makeText(this, "IP: " + ip, Toast.LENGTH_SHORT).show();
            }
        });
        builder.setNegativeButton("Отмена", null);
        builder.show();
    }
}