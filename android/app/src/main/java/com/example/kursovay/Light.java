package com.example.kursovay;

import android.annotation.SuppressLint;
import android.os.Bundle;
import android.view.View;
import android.widget.AdapterView;
import android.widget.ArrayAdapter;
import android.widget.CheckBox;
import android.widget.ImageView;
import android.widget.SeekBar;
import android.widget.Spinner;
import android.widget.TextView;
import android.widget.Toast;

import androidx.activity.EdgeToEdge;
import androidx.appcompat.app.AppCompatActivity;
import androidx.core.graphics.Insets;
import androidx.core.view.ViewCompat;
import androidx.core.view.WindowInsetsCompat;

import com.google.android.material.materialswitch.MaterialSwitch;

import org.json.JSONObject;

public class Light extends AppCompatActivity {

    MaterialSwitch swl;
    SeekBar sB;
    ImageView ivPictures;
    Spinner spinner, spinnerTimeout;
    CheckBox cbAutoLight;
    TextView tvLedStatus, tvAutoHint;

    boolean isUpdatingUI = false;

    String[] modes = {"cold", "warm", "neutral"};
    int[] timeoutValues = {30, 60, 120, 300, 600};
    String[] timeoutLabels = {"30 сек", "1 мин", "2 мин", "5 мин", "10 мин"};

    @SuppressLint("MissingInflatedId")
    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        EdgeToEdge.enable(this);
        setContentView(R.layout.activity_light);
        ViewCompat.setOnApplyWindowInsetsListener(findViewById(R.id.main), (v, insets) -> {
            Insets systemBars = insets.getInsets(WindowInsetsCompat.Type.systemBars());
            v.setPadding(systemBars.left, systemBars.top, systemBars.right, systemBars.bottom);
            return insets;
        });

        ivPictures      = findViewById(R.id.imageView);
        sB              = findViewById(R.id.seekBar);
        swl             = findViewById(R.id.switch1);
        spinner         = findViewById(R.id.spinner);
        spinnerTimeout  = findViewById(R.id.spinnerTimeout);
        cbAutoLight     = findViewById(R.id.cbAutoLight);
        tvLedStatus     = findViewById(R.id.tvLedStatus);
        tvAutoHint      = findViewById(R.id.tvAutoHint);

        ArrayAdapter<String> timeoutAdapter = new ArrayAdapter<>(this,
                android.R.layout.simple_spinner_item, timeoutLabels);
        timeoutAdapter.setDropDownViewResource(android.R.layout.simple_spinner_dropdown_item);
        spinnerTimeout.setAdapter(timeoutAdapter);

        sB.setMax(255);

        swl.setOnCheckedChangeListener((btn, checked) -> {
            if (isUpdatingUI) return;
            sendState();
        });

        sB.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            @Override public void onProgressChanged(SeekBar s, int p, boolean f) { updateBulbImage(p); }
            @Override public void onStartTrackingTouch(SeekBar s) {}
            @Override public void onStopTrackingTouch(SeekBar s) { sendState(); }
        });

        spinner.setOnItemSelectedListener(new AdapterView.OnItemSelectedListener() {
            @Override
            public void onItemSelected(AdapterView<?> p, View v, int pos, long id) {
                if (isUpdatingUI) return;
                sendState();
            }
            @Override public void onNothingSelected(AdapterView<?> p) {}
        });

        cbAutoLight.setOnCheckedChangeListener((btn, checked) -> {
            if (isUpdatingUI) return;
            updateAutoUI(checked);
            sendState();
        });

        spinnerTimeout.setOnItemSelectedListener(new AdapterView.OnItemSelectedListener() {
            @Override
            public void onItemSelected(AdapterView<?> p, View v, int pos, long id) {
                if (isUpdatingUI) return;
                sendTimeout(timeoutValues[pos]);
            }
            @Override public void onNothingSelected(AdapterView<?> p) {}
        });

        loadStatus();
    }

    private void updateAutoUI(boolean auto) {
        swl.setEnabled(!auto);
        sB.setEnabled(!auto);
        spinner.setEnabled(!auto);
        tvAutoHint.setVisibility(auto ? View.VISIBLE : View.GONE);
        spinnerTimeout.setVisibility(auto ? View.VISIBLE : View.GONE);
        findViewById(R.id.tvTimeoutLabel).setVisibility(auto ? View.VISIBLE : View.GONE);
    }

    private void updateBulbImage(int brightness) {
        if (brightness < 50) ivPictures.setImageResource(R.drawable.bulb1);
        else if (brightness < 100) ivPictures.setImageResource(R.drawable.bulb2);
        else if (brightness < 150) ivPictures.setImageResource(R.drawable.bulb3);
        else if (brightness < 200) ivPictures.setImageResource(R.drawable.bulb4);
        else ivPictures.setImageResource(R.drawable.bulb5);
    }

    private void sendState() {
        boolean auto = cbAutoLight.isChecked();
        EspApi.setLed(
                auto ? null : swl.isChecked(),
                auto ? null : sB.getProgress(),
                auto ? null : modes[spinner.getSelectedItemPosition()],
                auto, null,
                new EspApi.Callback() {
                    @Override public void onResult(String json) { applyStatus(json); }
                    @Override public void onError(String e) {
                        Toast.makeText(Light.this, "Ошибка: " + e, Toast.LENGTH_SHORT).show();
                    }
                });
    }

    private void sendTimeout(int seconds) {
        EspApi.setLed(null, null, null, null, seconds, new EspApi.Callback() {
            @Override public void onResult(String json) { applyStatus(json); }
            @Override public void onError(String e) {}
        });
    }

    private void loadStatus() {
        tvLedStatus.setText("Подключение...");
        EspApi.getLedStatus(new EspApi.Callback() {
            @Override public void onResult(String json) { applyStatus(json); }
            @Override public void onError(String e) { tvLedStatus.setText("Нет подключения"); }
        });
    }

    private void applyStatus(String json) {
        try {
            JSONObject obj = new JSONObject(json);
            boolean on = obj.optBoolean("on", false);
            int br = obj.optInt("brightness", 128);
            String mode = obj.optString("mode", "cold");
            boolean auto = obj.optBoolean("auto", false);
            int timeout = obj.optInt("timeout", 60);

            isUpdatingUI = true;
            swl.setChecked(on);
            sB.setProgress(br);
            updateBulbImage(br);
            cbAutoLight.setChecked(auto);
            updateAutoUI(auto);

            for (int i = 0; i < modes.length; i++) {
                if (modes[i].equals(mode)) { spinner.setSelection(i); break; }
            }
            for (int i = 0; i < timeoutValues.length; i++) {
                if (timeoutValues[i] == timeout) { spinnerTimeout.setSelection(i); break; }
            }
            isUpdatingUI = false;

            tvLedStatus.setText("Подключено");
        } catch (Exception e) {
            tvLedStatus.setText("Ошибка данных");
        }
    }

    public void onBackClick(View v) { finish(); }
}