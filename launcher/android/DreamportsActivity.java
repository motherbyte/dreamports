/*
 * Android Activity bridge for the Dreamports native launcher.
 * Loads SDL3 + libmain.so, configures display cutout short-edges mode,
 * exposes extracted nativeLibraryDir, and provides HTTPS requests to C via JNI.
 *
 * SPDX-License-Identifier: MIT
 */

package net.dreamports.launcher;

import android.os.Build;
import android.os.Bundle;
import android.view.WindowManager;
import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.net.HttpURLConnection;
import java.net.URL;
import java.nio.charset.StandardCharsets;
import java.util.Arrays;
import org.libsdl.app.SDLActivity;

public class DreamportsActivity extends SDLActivity {

    @Override
    protected String[] getLibraries() {
        return new String[] {
            "SDL3",
            "main"
        };
    }

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        if (Build.VERSION.SDK_INT >= 28 && getWindow() != null) {
            WindowManager.LayoutParams lp = getWindow().getAttributes();
            lp.layoutInDisplayCutoutMode = WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES;
            getWindow().setAttributes(lp);
        }
    }

    public String getNativeLibDir() {
        return getApplicationInfo().nativeLibraryDir;
    }

    private static final class DirectByteArrayOutputStream extends ByteArrayOutputStream {
        DirectByteArrayOutputStream(int initialCapacity) {
            super(Math.max(initialCapacity, 64));
        }

        void writeIntBE(int v) {
            write((v >>> 24) & 0xFF);
            write((v >>> 16) & 0xFF);
            write((v >>> 8) & 0xFF);
            write(v & 0xFF);
        }

        void patchIntBE(int offset, int v) {
            buf[offset] = (byte) ((v >>> 24) & 0xFF);
            buf[offset + 1] = (byte) ((v >>> 16) & 0xFF);
            buf[offset + 2] = (byte) ((v >>> 8) & 0xFF);
            buf[offset + 3] = (byte) (v & 0xFF);
        }

        byte[] toExactByteArray() {
            if (buf.length == count) {
                return buf;
            }
            return Arrays.copyOf(buf, count);
        }
    }

    private static byte[] packResult(int status, String location, byte[] payload) {
        byte[] locBytes = location != null ? location.getBytes(StandardCharsets.UTF_8) : new byte[0];
        byte[] bodyBytes = payload != null ? payload : new byte[0];
        DirectByteArrayOutputStream out = new DirectByteArrayOutputStream(12 + locBytes.length + bodyBytes.length);
        out.writeIntBE(status);
        out.writeIntBE(locBytes.length);
        if (locBytes.length > 0) out.write(locBytes, 0, locBytes.length);
        out.writeIntBE(bodyBytes.length);
        if (bodyBytes.length > 0) out.write(bodyBytes, 0, bodyBytes.length);
        return out.toExactByteArray();
    }

    public byte[] httpRequest(
        String method,
        String urlStr,
        String bearerToken,
        String acceptHeader,
        byte[] bodyBytes,
        int timeoutMs,
        int maxResponseBytes
    ) {
        if (urlStr == null || urlStr.isEmpty()) {
            return packResult(-1, null, "Empty HTTP URL.".getBytes(StandardCharsets.UTF_8));
        }
        int limit = maxResponseBytes > 0 ? maxResponseBytes : (2 * 1024 * 1024);
        int timeout = timeoutMs > 0 ? timeoutMs : 10000;
        HttpURLConnection conn = null;
        try {
            URL url = new URL(urlStr);
            conn = (HttpURLConnection) url.openConnection();
            conn.setInstanceFollowRedirects(false);
            conn.setConnectTimeout(timeout);
            conn.setReadTimeout(timeout);
            conn.setRequestMethod(method != null && !method.isEmpty() ? method : "GET");
            conn.setRequestProperty("User-Agent", "dreamports-launcher/1.0");
            if (acceptHeader != null && !acceptHeader.isEmpty()) {
                conn.setRequestProperty("Accept", acceptHeader);
            }
            if (bearerToken != null && !bearerToken.isEmpty()) {
                conn.setRequestProperty("Authorization", "Bearer " + bearerToken);
            }
            if ("POST".equals(method) && bodyBytes != null) {
                conn.setDoOutput(true);
                conn.setRequestProperty("Content-Type", "application/json");
                conn.setFixedLengthStreamingMode(bodyBytes.length);
                try (OutputStream os = conn.getOutputStream()) {
                    os.write(bodyBytes);
                }
            }

            int status = conn.getResponseCode();
            String location = conn.getHeaderField("Location");
            long contentLength = conn.getContentLengthLong();
            if (contentLength > limit) {
                return packResult(-1, null, "HTTP response exceeded maximum size.".getBytes(StandardCharsets.UTF_8));
            }
            byte[] locBytes = location != null ? location.getBytes(StandardCharsets.UTF_8) : new byte[0];
            int headerBytes = 12 + locBytes.length;
            int initialCap = contentLength >= 0
                ? headerBytes + (int) contentLength
                : headerBytes + Math.min(limit, 8192);
            DirectByteArrayOutputStream out = new DirectByteArrayOutputStream(initialCap);
            out.writeIntBE(status);
            out.writeIntBE(locBytes.length);
            if (locBytes.length > 0) out.write(locBytes, 0, locBytes.length);
            int bodyLenOffset = out.size();
            out.writeIntBE(0);

            InputStream stream = status >= 400 ? conn.getErrorStream() : conn.getInputStream();
            int total = 0;
            if (stream != null) {
                try (InputStream in = stream) {
                    byte[] chunk = new byte[16384];
                    int n;
                    while ((n = in.read(chunk)) >= 0) {
                        if (n == 0) continue;
                        if (n > limit - total) {
                            return packResult(-1, null, "HTTP response exceeded maximum size.".getBytes(StandardCharsets.UTF_8));
                        }
                        out.write(chunk, 0, n);
                        total += n;
                    }
                }
            }
            if (contentLength >= 0 && status != 204 && status != 304 && total < contentLength) {
                return packResult(-1, null, "HTTP response was truncated before reaching Content-Length.".getBytes(StandardCharsets.UTF_8));
            }
            out.patchIntBE(bodyLenOffset, total);
            return out.toExactByteArray();
        } catch (Throwable err) {
            String msg = err.getMessage();
            if (msg == null || msg.isEmpty()) msg = err.getClass().getSimpleName();
            return packResult(-1, null, msg.getBytes(StandardCharsets.UTF_8));
        } finally {
            if (conn != null) conn.disconnect();
        }
    }
}
