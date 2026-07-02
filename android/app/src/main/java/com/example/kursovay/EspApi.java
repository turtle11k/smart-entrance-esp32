package com.example.kursovay;

import android.content.Context;
import android.content.SharedPreferences;
import android.os.Handler;
import android.os.Looper;

import java.io.BufferedReader;
import java.io.InputStreamReader;
import java.net.HttpURLConnection;
import java.net.URL;
import java.net.URLEncoder;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

public class EspApi {

    private static String BASE_URL = "http://192.168.4.1";
    private static final ExecutorService executor = Executors.newCachedThreadPool();
    private static final Handler mainHandler = new Handler(Looper.getMainLooper());

    public interface Callback {
        void onResult(String json);
        void onError(String error);
    }

    public static void init(Context ctx) {
        SharedPreferences prefs = ctx.getSharedPreferences("esp_prefs", Context.MODE_PRIVATE);
        String savedIp = prefs.getString("esp_ip", "192.168.4.1");
        setBaseUrl(savedIp);
    }

    public static void setBaseUrl(String ip) {
        if (!ip.startsWith("http")) ip = "http://" + ip;
        BASE_URL = ip;
    }

    public static String getBaseUrl() { return BASE_URL; }

    public static String getStreamUrl() {
        String url = BASE_URL.replaceAll(":\\d+$", "");
        return url + ":81/stream";
    }

    public static void saveIp(Context ctx, String ip) {
        ctx.getSharedPreferences("esp_prefs", Context.MODE_PRIVATE)
                .edit().putString("esp_ip", ip).apply();
        setBaseUrl(ip);
    }

    public static void getTemperature(Callback cb) { httpGet("/temperature", cb); }
    public static void getAirQuality(Callback cb) { httpGet("/air", cb); }
    public static void getMotion(Callback cb) { httpGet("/motion", cb); }
    public static void checkConnection(Callback cb) { httpGet("/motion", cb); }
    public static void getLedStatus(Callback cb) { httpGet("/led/status", cb); }

    public static void setLed(Boolean state, Integer brightness, String mode,
                              Boolean auto, Integer timeout, Callback cb) {
        StringBuilder params = new StringBuilder();
        if (state != null) append(params, "state", state ? "on" : "off");
        if (brightness != null) append(params, "brightness", String.valueOf(brightness));
        if (mode != null) append(params, "mode", mode);
        if (auto != null) append(params, "auto", auto ? "on" : "off");
        if (timeout != null) append(params, "timeout", String.valueOf(timeout));
        httpGet("/led?" + params, cb);
    }

    public static void getWifiStatus(Callback cb) { httpGet("/wifi/status", cb); }
    public static void scanWifi(Callback cb) { httpGet("/wifi/scan", 15, cb); }

    public static void configWifi(String ssid, String pass, Callback cb) {
        try {
            String path = "/wifi/config?ssid=" + URLEncoder.encode(ssid, "UTF-8")
                    + "&pass=" + URLEncoder.encode(pass, "UTF-8");
            httpGet(path, 20, cb);
        } catch (Exception e) {
            mainHandler.post(() -> cb.onError(e.getMessage()));
        }
    }

    public static void resetWifi(Callback cb) { httpGet("/wifi/reset", cb); }
    public static void getLog(Callback cb) { httpGet("/log", cb); }

    private static void append(StringBuilder sb, String key, String val) {
        if (sb.length() > 0) sb.append("&");
        sb.append(key).append("=").append(val);
    }

    private static void httpGet(String path, Callback cb) { httpGet(path, 5, cb); }

    private static void httpGet(String path, int timeoutSec, Callback cb) {
        executor.execute(() -> {
            try {
                URL url = new URL(BASE_URL + path);
                HttpURLConnection conn = (HttpURLConnection) url.openConnection();
                conn.setRequestMethod("GET");
                conn.setConnectTimeout(timeoutSec * 1000);
                conn.setReadTimeout(timeoutSec * 1000);

                int code = conn.getResponseCode();
                BufferedReader br = new BufferedReader(new InputStreamReader(
                        code >= 200 && code < 300
                                ? conn.getInputStream() : conn.getErrorStream()));
                StringBuilder sb = new StringBuilder();
                String line;
                while ((line = br.readLine()) != null) sb.append(line);
                br.close();
                conn.disconnect();

                String body = sb.toString();
                mainHandler.post(() -> {
                    if (code >= 200 && code < 300) cb.onResult(body);
                    else cb.onError("HTTP " + code);
                });
            } catch (Exception e) {
                mainHandler.post(() -> cb.onError(
                        e.getMessage() != null ? e.getMessage() : "Ошибка подключения"));
            }
        });
    }
}