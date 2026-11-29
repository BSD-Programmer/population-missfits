package com.rebelcitizens.vr;

import android.content.Context;
import android.util.Log;

import org.json.JSONException;
import org.json.JSONObject;

import java.util.UUID;
import java.util.concurrent.Executors;
import java.util.concurrent.ScheduledExecutorService;
import java.util.concurrent.TimeUnit;
import java.util.concurrent.atomic.AtomicBoolean;
import java.util.concurrent.atomic.AtomicReference;

import okhttp3.OkHttpClient;
import okhttp3.Request;
import okhttp3.Response;
import okhttp3.WebSocket;
import okhttp3.WebSocketListener;
import okio.ByteString;

public final class BackendBridge {
    public static final String BASE_URL =
            "https://rebel-citizens-weur.rebelcitizens.workers.dev";
    private static final String WEBSOCKET_URL =
            "wss://rebel-citizens-weur.rebelcitizens.workers.dev"
                    + "/rooms/city-center-v105/websocket";
    private static final String TAG = "RebelCitizensBackend";
    private static final int MAX_MESSAGE_BYTES = 16 * 1024;
    private static final ScheduledExecutorService RECONNECT_EXECUTOR =
            Executors.newSingleThreadScheduledExecutor(runnable -> {
                Thread thread = new Thread(runnable, "rebel-backend-reconnect");
                thread.setDaemon(true);
                return thread;
            });
    private static final OkHttpClient CLIENT = new OkHttpClient.Builder()
            .pingInterval(15, TimeUnit.SECONDS)
            .connectTimeout(8, TimeUnit.SECONDS)
            .readTimeout(0, TimeUnit.MILLISECONDS)
            .build();
    private static final AtomicReference<WebSocket> ACTIVE_SOCKET = new AtomicReference<>();
    private static final AtomicBoolean STARTED = new AtomicBoolean(false);
    private static final AtomicBoolean STOPPED = new AtomicBoolean(false);
    private static final AtomicBoolean RECONNECT_SCHEDULED = new AtomicBoolean(false);
    private static volatile Context applicationContext;
    private static volatile String playerId;
    private static volatile int reconnectAttempt;

    private BackendBridge() {}

    public static void start(Context context) {
        if (!STARTED.compareAndSet(false, true)) return;
        applicationContext = context.getApplicationContext();
        playerId = applicationContext
                .getSharedPreferences("rebel_multiplayer", Context.MODE_PRIVATE)
                .getString("player_id", null);
        if (playerId == null) {
            playerId = UUID.randomUUID().toString().replace("-", "");
            applicationContext
                    .getSharedPreferences("rebel_multiplayer", Context.MODE_PRIVATE)
                    .edit()
                    .putString("player_id", playerId)
                    .apply();
        }
        STOPPED.set(false);
        openSocket();
    }

    public static void publishState(
            float x,
            float y,
            float z,
            float yaw,
            float health,
            int weapon
    ) {
        WebSocket socket = ACTIVE_SOCKET.get();
        if (socket == null) return;
        try {
            JSONObject event = new JSONObject()
                    .put("type", "state")
                    .put("playerId", playerId)
                    .put("x", x)
                    .put("y", y)
                    .put("z", z)
                    .put("yaw", yaw)
                    .put("health", health)
                    .put("weapon", weapon);
            if (!socket.send(event.toString())) {
                Log.w(TAG, "WEUR multiplayer send queue is full");
            }
        } catch (JSONException error) {
            Log.e(TAG, "Unable to serialize multiplayer state", error);
        }
    }

    public static void shutdown() {
        STOPPED.set(true);
        WebSocket socket = ACTIVE_SOCKET.getAndSet(null);
        if (socket != null) socket.close(1000, "application shutdown");
    }

    private static void openSocket() {
        if (STOPPED.get() || ACTIVE_SOCKET.get() != null ||
                applicationContext == null || playerId == null) return;
        Request request = new Request.Builder()
                .url(WEBSOCKET_URL + "?player=" + playerId)
                .build();
        CLIENT.newWebSocket(request, new WebSocketListener() {
            @Override
            public void onOpen(WebSocket webSocket, Response response) {
                ACTIVE_SOCKET.set(webSocket);
                reconnectAttempt = 0;
                RECONNECT_SCHEDULED.set(false);
                Log.i(TAG, "Connected to live WEUR multiplayer room");
            }

            @Override
            public void onMessage(WebSocket webSocket, String text) {
                if (text.length() > MAX_MESSAGE_BYTES) {
                    webSocket.close(1009, "message exceeds 16 KiB");
                    return;
                }
                handleEvent(text);
            }

            @Override
            public void onMessage(WebSocket webSocket, ByteString bytes) {
                if (bytes.size() > MAX_MESSAGE_BYTES) {
                    webSocket.close(1009, "message exceeds 16 KiB");
                    return;
                }
                handleEvent(bytes.utf8());
            }

            @Override
            public void onClosing(WebSocket webSocket, int code, String reason) {
                webSocket.close(code, reason);
            }

            @Override
            public void onClosed(WebSocket webSocket, int code, String reason) {
                ACTIVE_SOCKET.compareAndSet(webSocket, null);
                scheduleReconnect();
            }

            @Override
            public void onFailure(WebSocket webSocket, Throwable error, Response response) {
                ACTIVE_SOCKET.compareAndSet(webSocket, null);
                Log.w(TAG, "WEUR multiplayer connection failed", error);
                scheduleReconnect();
            }
        });
    }

    private static void scheduleReconnect() {
        if (STOPPED.get() || !RECONNECT_SCHEDULED.compareAndSet(false, true)) return;
        int cappedAttempt = Math.min(reconnectAttempt++, 5);
        long delaySeconds = Math.min(30L, 1L << cappedAttempt);
        RECONNECT_EXECUTOR.schedule(() -> {
            RECONNECT_SCHEDULED.set(false);
            openSocket();
        }, delaySeconds, TimeUnit.SECONDS);
    }

    private static boolean isSafePlayerId(String candidate) {
        if (candidate.length() > 64) return false;
        for (int index = 0; index < candidate.length(); ++index) {
            char value = candidate.charAt(index);
            if (!Character.isLetterOrDigit(value) && value != '_' && value != '-') {
                return false;
            }
        }
        return true;
    }

    private static void handleEvent(String payload) {
        try {
            JSONObject event = new JSONObject(payload);
            String type = event.optString("type", "");
            String remotePlayerId = event.optString("playerId", "");
            if (remotePlayerId.isEmpty() || remotePlayerId.equals(playerId)) return;
            if (!isSafePlayerId(remotePlayerId)) {
                Log.w(TAG, "Discarding WEUR event with unsafe player id");
                return;
            }
            if ("state".equals(type)) {
                nativeOnPlayerState(
                        remotePlayerId,
                        (float) event.getDouble("x"),
                        (float) event.getDouble("y"),
                        (float) event.getDouble("z"),
                        (float) event.getDouble("yaw"),
                        (float) event.getDouble("health"),
                        event.optInt("weapon", 0));
            } else if ("player_left".equals(type)) {
                nativeOnPlayerLeft(remotePlayerId);
            }
        } catch (JSONException error) {
            Log.w(TAG, "Discarding invalid WEUR multiplayer event", error);
        }
    }

    private static native void nativeOnPlayerState(
            String playerId,
            float x,
            float y,
            float z,
            float yaw,
            float health,
            int weapon);

    private static native void nativeOnPlayerLeft(String playerId);
}
