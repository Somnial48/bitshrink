package md.utm.bitshrink;

import android.app.Activity;
import android.content.ActivityNotFoundException;
import android.content.Intent;
import android.database.Cursor;
import android.graphics.Color;
import android.net.Uri;
import android.os.Bundle;
import android.provider.OpenableColumns;
import android.util.Base64;
import android.view.View;
import android.webkit.JavascriptInterface;
import android.webkit.ValueCallback;
import android.webkit.WebChromeClient;
import android.webkit.WebResourceRequest;
import android.webkit.WebResourceResponse;
import android.webkit.WebSettings;
import android.webkit.WebView;
import android.webkit.WebViewClient;
import android.widget.Toast;

import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.ArrayList;
import java.util.HashMap;
import java.util.List;
import java.util.Map;

/**
 * BitShrink pentru Android: aceeasi interfata si acelasi nucleu (libbitshrink compilata in WebAssembly) ca
 * site-ul, cu toate fisierele in APK. Paginile se servesc dintr-o adresa https interceptata (nu din file://),
 * ca WebAssembly si Web Worker-ul sa functioneze; aplicatia nu are acces la internet.
 */
public class MainActivity extends Activity {
    private static final String GAZDA = "https://bitshrink.local/";
    private static final int ALEGE = 1, SALVEAZA = 2;
    private static final long MAX = 256L << 20;                      /* fisiere primite: cel mult 256 MB */
    private static final Map<String, String> TIPURI = new HashMap<>();
    static {
        TIPURI.put("html", "text/html"); TIPURI.put("js", "text/javascript"); TIPURI.put("css", "text/css");
        TIPURI.put("wasm", "application/wasm"); TIPURI.put("json", "application/json"); TIPURI.put("png", "image/png");
        TIPURI.put("svg", "image/svg+xml"); TIPURI.put("ico", "image/x-icon"); TIPURI.put("txt", "text/plain");
    }
    /* aceleasi antete de securitate ca site-ul (scripts/gazduieste_site.py) */
    private static final String CSP = "default-src 'self'; script-src 'self' 'wasm-unsafe-eval'; worker-src 'self'; "
            + "img-src 'self' data: blob:; style-src 'self'; font-src 'self'; connect-src 'self'; frame-ancestors 'none'; "
            + "base-uri 'none'; form-action 'none'";

    private WebView web;
    private ValueCallback<Uri[]> alegere;
    private byte[] deSalvat;
    private boolean incarcat;
    private final List<String[]> primite = new ArrayList<>();       /* {nume, base64} */

    @Override
    protected void onCreate(Bundle stare) {
        super.onCreate(stare);
        getWindow().setStatusBarColor(Color.rgb(16, 78, 64));
        web = new WebView(this);
        web.setBackgroundColor(Color.rgb(246, 245, 241));
        WebSettings s = web.getSettings();
        s.setJavaScriptEnabled(true);
        s.setDomStorageEnabled(true);
        s.setAllowFileAccess(false);
        s.setAllowContentAccess(false);
        s.setSupportZoom(false);
        web.addJavascriptInterface(new Punte(), "BitShrinkAndroid");
        web.setWebViewClient(new WebViewClient() {
            @Override
            public WebResourceResponse shouldInterceptRequest(WebView v, WebResourceRequest r) {
                return dinApk(r.getUrl());
            }

            @Override
            public boolean shouldOverrideUrlLoading(WebView v, WebResourceRequest r) {
                Uri u = r.getUrl();
                if (u.toString().startsWith(GAZDA)) return false;
                try { startActivity(new Intent(Intent.ACTION_VIEW, u)); } catch (ActivityNotFoundException e) { /* nimic */ }
                return true;                                         /* legaturile externe: in browser */
            }

            @Override
            public void onPageFinished(WebView v, String url) {
                incarcat = true;
                trimitePrimite();
            }
        });
        web.setWebChromeClient(new WebChromeClient() {
            @Override
            public boolean onShowFileChooser(WebView v, ValueCallback<Uri[]> cb, FileChooserParams p) {
                if (alegere != null) alegere.onReceiveValue(null);
                alegere = cb;
                Intent i = new Intent(Intent.ACTION_GET_CONTENT);
                i.addCategory(Intent.CATEGORY_OPENABLE);
                i.setType("*/*");
                i.putExtra(Intent.EXTRA_ALLOW_MULTIPLE, p.getMode() == FileChooserParams.MODE_OPEN_MULTIPLE);
                try { startActivityForResult(Intent.createChooser(i, "Alege fișierele"), ALEGE); }
                catch (ActivityNotFoundException e) { alegere = null; return false; }
                return true;
            }
        });
        setContentView(web);
        primeste(getIntent());
        web.loadUrl(GAZDA + "aplicatie/index.html");
    }

    /* fisierele aplicatiei, din assets/site (GENERAT de scripts/build_apk.py) */
    private WebResourceResponse dinApk(Uri u) {
        if (!u.toString().startsWith(GAZDA)) return new WebResourceResponse("text/plain", "utf-8", 403, "Interzis", null, null);
        String cale = u.getPath() == null ? "" : u.getPath();
        if (cale.endsWith("/")) cale += "index.html";
        if (cale.contains("..")) return new WebResourceResponse("text/plain", "utf-8", 403, "Interzis", null, null);
        int p = cale.lastIndexOf('.');
        String tip = TIPURI.get(p >= 0 ? cale.substring(p + 1).toLowerCase() : "");
        Map<String, String> antete = new HashMap<>();
        antete.put("Content-Security-Policy", CSP);
        antete.put("X-Content-Type-Options", "nosniff");
        antete.put("Cache-Control", "no-store");
        try {
            InputStream in = getAssets().open("site" + cale);
            return new WebResourceResponse(tip == null ? "application/octet-stream" : tip,
                    tip != null && tip.startsWith("text") ? "utf-8" : null, 200, "OK", antete, in);
        } catch (IOException e) {
            return new WebResourceResponse("text/plain", "utf-8", 404, "Lipsa", antete, null);
        }
    }

    @Override
    protected void onNewIntent(Intent i) {
        super.onNewIntent(i);
        primeste(i);
        trimitePrimite();
    }

    /* „Trimite catre BitShrink” si deschiderea unei arhive .bshk */
    private void primeste(Intent i) {
        if (i == null) return;
        List<Uri> uris = new ArrayList<>();
        String a = i.getAction();
        if (Intent.ACTION_SEND.equals(a)) {
            Uri u = i.getParcelableExtra(Intent.EXTRA_STREAM);
            if (u != null) uris.add(u);
        } else if (Intent.ACTION_SEND_MULTIPLE.equals(a)) {
            ArrayList<Uri> l = i.getParcelableArrayListExtra(Intent.EXTRA_STREAM);
            if (l != null) uris.addAll(l);
        } else if (Intent.ACTION_VIEW.equals(a) && i.getData() != null) {
            uris.add(i.getData());
        }
        for (Uri u : uris) {
            try {
                byte[] d = citeste(u);
                synchronized (primite) { primite.add(new String[]{nume(u), Base64.encodeToString(d, Base64.NO_WRAP)}); }
            } catch (IOException e) {
                Toast.makeText(this, "Nu pot citi fișierul: " + e.getMessage(), Toast.LENGTH_LONG).show();
            }
        }
    }

    private void trimitePrimite() {
        boolean are;
        synchronized (primite) { are = !primite.isEmpty(); }
        if (incarcat && are) web.evaluateJavascript("window.BitShrinkPrimite && window.BitShrinkPrimite()", null);
    }

    private byte[] citeste(Uri u) throws IOException {
        try (InputStream in = getContentResolver().openInputStream(u)) {
            if (in == null) throw new IOException("flux indisponibil");
            ByteArrayOutputStream o = new ByteArrayOutputStream();
            byte[] b = new byte[1 << 16];
            long total = 0;
            for (int k; (k = in.read(b)) > 0; ) {
                total += k;
                if (total > MAX) throw new IOException("fișier mai mare de 256 MB; folosiți aplicația de calculator");
                o.write(b, 0, k);
            }
            return o.toByteArray();
        }
    }

    private String nume(Uri u) {
        try (Cursor c = getContentResolver().query(u, new String[]{OpenableColumns.DISPLAY_NAME}, null, null, null)) {
            if (c != null && c.moveToFirst()) {
                String n = c.getString(0);
                if (n != null && !n.isEmpty()) return n;
            }
        } catch (RuntimeException e) { /* nume implicit */ }
        String s = u.getLastPathSegment();
        return s == null ? "fisier" : s;
    }

    /* puntea JavaScript: salvarea rezultatelor si fisierele primite (doar text si base64, fara eval) */
    private class Punte {
        @JavascriptInterface
        public void salveaza(String nume, String b64) {
            final byte[] d = Base64.decode(b64, Base64.DEFAULT);
            final String n = nume == null || nume.isEmpty() ? "rezultat" : nume;
            runOnUiThread(() -> {
                deSalvat = d;
                Intent i = new Intent(Intent.ACTION_CREATE_DOCUMENT);
                i.addCategory(Intent.CATEGORY_OPENABLE);
                i.setType("application/octet-stream");
                i.putExtra(Intent.EXTRA_TITLE, n);
                try { startActivityForResult(i, SALVEAZA); }
                catch (ActivityNotFoundException e) { Toast.makeText(MainActivity.this, "Nu pot salva fișierul", Toast.LENGTH_LONG).show(); }
            });
        }

        @JavascriptInterface
        public String primite() {
            StringBuilder j = new StringBuilder("[");
            synchronized (primite) {
                for (int k = 0; k < primite.size(); k++) {
                    String[] f = primite.get(k);
                    if (k > 0) j.append(',');
                    j.append("{\"name\":\"").append(f[0].replace("\\", "\\\\").replace("\"", "\\\"")).append("\",\"b64\":\"").append(f[1]).append("\"}");
                }
                primite.clear();
            }
            return j.append(']').toString();
        }
    }

    @Override
    protected void onActivityResult(int cod, int rezultat, Intent date) {
        super.onActivityResult(cod, rezultat, date);
        if (cod == ALEGE) {
            Uri[] r = null;
            if (rezultat == RESULT_OK && date != null) {
                if (date.getClipData() != null) {
                    r = new Uri[date.getClipData().getItemCount()];
                    for (int k = 0; k < r.length; k++) r[k] = date.getClipData().getItemAt(k).getUri();
                } else if (date.getData() != null) r = new Uri[]{date.getData()};
            }
            if (alegere != null) alegere.onReceiveValue(r);
            alegere = null;
        } else if (cod == SALVEAZA) {
            byte[] d = deSalvat;
            deSalvat = null;
            if (rezultat != RESULT_OK || date == null || date.getData() == null || d == null) return;
            try (OutputStream o = getContentResolver().openOutputStream(date.getData())) {
                if (o == null) throw new IOException("destinatie indisponibila");
                o.write(d);
                Toast.makeText(this, "Salvat", Toast.LENGTH_SHORT).show();
            } catch (IOException e) {
                Toast.makeText(this, "Nu am putut salva: " + e.getMessage(), Toast.LENGTH_LONG).show();
            }
        }
    }

    @Override
    public void onBackPressed() {
        if (web.canGoBack()) web.goBack(); else super.onBackPressed();
    }

    @Override
    protected void onDestroy() {
        web.setVisibility(View.GONE);
        web.destroy();
        super.onDestroy();
    }
}
