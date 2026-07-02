package com.example.kursovay;

import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.view.View;
import android.widget.ArrayAdapter;
import android.widget.Button;
import android.widget.CheckBox;
import android.widget.ListView;
import android.widget.ProgressBar;

import androidx.activity.EdgeToEdge;
import androidx.appcompat.app.AppCompatActivity;
import androidx.core.graphics.Insets;
import androidx.core.view.ViewCompat;
import androidx.core.view.WindowInsetsCompat;

import org.json.JSONArray;

import java.util.ArrayList;

public class LogActivity extends AppCompatActivity {

    ListView lvLog;
    CheckBox cbAutoRefresh;
    Button btnRefresh;
    ProgressBar progressLog;
    ArrayAdapter<String> adapter;
    ArrayList<String> logLines = new ArrayList<>();

    Handler handler = new Handler(Looper.getMainLooper());
    private final Runnable autoRefresh = new Runnable() {
        @Override
        public void run() {
            if (cbAutoRefresh.isChecked()) {
                fetchLog();
                handler.postDelayed(this, 3000);
            }
        }
    };

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        EdgeToEdge.enable(this);
        setContentView(R.layout.activity_log);
        ViewCompat.setOnApplyWindowInsetsListener(findViewById(R.id.main), (v, insets) -> {
            Insets systemBars = insets.getInsets(WindowInsetsCompat.Type.systemBars());
            v.setPadding(systemBars.left, systemBars.top, systemBars.right, systemBars.bottom);
            return insets;
        });

        lvLog = findViewById(R.id.lvLog);
        cbAutoRefresh = findViewById(R.id.cbAutoRefresh);
        btnRefresh = findViewById(R.id.btnRefresh);
        progressLog = findViewById(R.id.progressLog);

        adapter = new ArrayAdapter<>(this, android.R.layout.simple_list_item_1, logLines);
        lvLog.setAdapter(adapter);

        btnRefresh.setOnClickListener(v -> fetchLog());
        cbAutoRefresh.setOnCheckedChangeListener((btn, checked) -> {
            if (checked) handler.postDelayed(autoRefresh, 3000);
            else handler.removeCallbacks(autoRefresh);
        });

        fetchLog();
    }

    @Override
    protected void onResume() {
        super.onResume();
        if (cbAutoRefresh.isChecked()) handler.postDelayed(autoRefresh, 3000);
    }

    @Override
    protected void onPause() {
        super.onPause();
        handler.removeCallbacks(autoRefresh);
    }

    private void fetchLog() {
        progressLog.setVisibility(View.VISIBLE);
        EspApi.getLog(new EspApi.Callback() {
            @Override
            public void onResult(String json) {
                progressLog.setVisibility(View.GONE);
                try {
                    JSONArray arr = new JSONArray(json);
                    logLines.clear();
                    for (int i = 0; i < arr.length(); i++) {
                        logLines.add(arr.getString(i));
                    }
                    adapter.notifyDataSetChanged();
                } catch (Exception ignored) {}
            }
            @Override
            public void onError(String error) {
                progressLog.setVisibility(View.GONE);
            }
        });
    }

    public void onBackClick(View v) { finish(); }
}