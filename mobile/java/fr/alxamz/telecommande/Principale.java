package fr.alxamz.telecommande;

import android.annotation.SuppressLint;
import android.app.Activity;
import android.app.AlertDialog;
import android.content.Intent;
import android.content.SharedPreferences;
import android.net.Uri;
import android.os.Bundle;
import android.speech.RecognizerIntent;
import android.util.Base64;
import android.view.Gravity;
import android.view.KeyEvent;
import android.view.View;
import android.webkit.JavascriptInterface;
import android.webkit.WebResourceError;
import android.webkit.WebResourceRequest;
import android.webkit.WebView;
import android.webkit.WebViewClient;
import android.widget.Button;
import android.widget.EditText;
import android.widget.FrameLayout;
import android.widget.ImageView;
import android.widget.LinearLayout;
import android.widget.TextView;
import java.io.InputStream;
import java.net.HttpURLConnection;
import java.net.Inet4Address;
import java.net.InetAddress;
import java.net.NetworkInterface;
import java.net.URL;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.Collections;
import java.util.List;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import java.util.concurrent.TimeUnit;
import java.util.concurrent.atomic.AtomicReference;
import java.util.regex.Matcher;
import java.util.regex.Pattern;
import javax.crypto.Mac;
import javax.crypto.spec.SecretKeySpec;
import org.json.JSONObject;

/**
 * Télécommande de la version PC. Le PC fournit la page ; l'application ajoute ce qu'un navigateur ne sait pas faire :
 * la dictée du téléphone, les touches de volume, et retrouver le PC quand son adresse a changé.
 */
public class Principale extends Activity {
    private static final int PORT = 8099, DICTEE = 1;
    private static final Pattern CLE = Pattern.compile("[A-Za-z0-9_-]{22}");
    // Adresses privées seulement : un lien piégé ne peut pas ouvrir un site d'Internet ici.
    private static final Pattern HOTE = Pattern.compile("(10\\.\\d{1,3}|192\\.168|172\\.(1[6-9]|2\\d|3[01]))\\.\\d{1,3}\\.\\d{1,3}");
    private static final Pattern LIEN = Pattern.compile("(?:https?://)?([0-9.]+)(?::" + PORT + ")?/?(?:#k=([A-Za-z0-9_-]{22}))?");

    private SharedPreferences memoire;
    private FrameLayout racine;
    private WebView page;
    private LinearLayout accueil;
    private TextView message;
    private boolean prete, cherche;
    private final Runnable tropLong = () -> {  // PC éteint ou bloqué : sans cela, l'écran resterait noir une minute ou plus
        prete = false;
        page.stopLoading();
        chercher();
    };

    @Override
    protected void onCreate(Bundle b) {
        super.onCreate(b);
        memoire = getSharedPreferences("pc", MODE_PRIVATE);
        racine = new FrameLayout(this);
        racine.setBackgroundColor(0xFF0B1016);
        creerPage();
        creerAccueil();
        setContentView(racine);
        if (lireLien(getIntent())) return;
        if (memoire.getString("hote", "").isEmpty()) chercher();
        else ouvrir();
    }

    @Override
    protected void onNewIntent(Intent i) {
        super.onNewIntent(i);
        lireLien(i);
    }

    // ------------------------------------------------------------ Page du PC
    @SuppressLint({"SetJavaScriptEnabled", "AddJavascriptInterface"})
    private void creerPage() {
        page = new WebView(this);
        page.setBackgroundColor(0xFF0B1016);
        page.getSettings().setJavaScriptEnabled(true);
        page.getSettings().setDomStorageEnabled(true);
        page.getSettings().setAllowFileAccess(false);
        page.getSettings().setAllowContentAccess(false);
        page.addJavascriptInterface(new Pont(), "ALX");
        page.setWebViewClient(new WebViewClient() {
            @Override
            public boolean shouldOverrideUrlLoading(WebView v, WebResourceRequest r) {
                Uri u = r.getUrl();
                return !(memoire.getString("hote", "").equals(u.getHost()) && u.getPort() == PORT);  // rien d'autre que le PC
            }

            @Override
            public void onReceivedError(WebView v, WebResourceRequest r, WebResourceError e) {
                if (!r.isForMainFrame()) return;
                racine.removeCallbacks(tropLong);
                prete = false;
                chercher();
            }

            @Override
            public void onPageFinished(WebView v, String u) {
                if (!prete || !u.startsWith("http")) return;
                racine.removeCallbacks(tropLong);
                montrer(true, null);
            }
        });
        racine.addView(page, new FrameLayout.LayoutParams(-1, -1));
    }

    private void ouvrir() {
        String k = memoire.getString("cle", "");
        prete = true;
        montrer(false, getString(R.string.cherche));
        racine.removeCallbacks(tropLong);
        racine.postDelayed(tropLong, 6000);
        page.loadUrl("about:blank");  // sinon, changer seulement ce qui suit # ne recharge pas la page
        page.loadUrl("http://" + memoire.getString("hote", "") + ":" + PORT + "/" + (k.isEmpty() ? "" : "#k=" + k));  // sans clé, la page demande le code affiché sur le PC
    }

    private void ouvrir(String hote, String cle) {
        memoire.edit().putString("hote", hote).putString("cle", cle).apply();
        ouvrir();
    }

    // ------------------------------------------------------------ Écran sans PC
    private int dp(int n) {
        return Math.round(n * getResources().getDisplayMetrics().density);
    }

    private void creerAccueil() {
        accueil = new LinearLayout(this);
        accueil.setOrientation(LinearLayout.VERTICAL);
        accueil.setGravity(Gravity.CENTER);
        accueil.setPadding(dp(30), dp(30), dp(30), dp(30));
        accueil.setBackgroundColor(0xFF0B1016);
        ImageView logo = new ImageView(this);
        logo.setImageResource(R.drawable.icone);
        accueil.addView(logo, new LinearLayout.LayoutParams(dp(110), dp(110)));
        TextView titre = new TextView(this);
        titre.setText(R.string.titre);
        titre.setTextSize(24);
        titre.setTextColor(0xFFF7F9FC);
        titre.setPadding(0, dp(22), 0, dp(10));
        accueil.addView(titre, new LinearLayout.LayoutParams(-2, -2));
        message = new TextView(this);
        message.setTextSize(16);
        message.setTextColor(0xFFAAB4C3);
        message.setGravity(Gravity.CENTER);
        accueil.addView(message, new LinearLayout.LayoutParams(-1, -2));
        bouton(R.string.chercher, v -> chercher());
        bouton(R.string.adresse, v -> adresse());
        racine.addView(accueil, new FrameLayout.LayoutParams(-1, -1));
    }

    private void bouton(int texte, View.OnClickListener f) {
        Button b = new Button(this);
        b.setText(texte);
        b.setAllCaps(false);
        b.setTextSize(16);
        b.setTextColor(0xFFF7F9FC);
        b.setBackgroundResource(R.drawable.bouton);
        b.setOnClickListener(f);
        LinearLayout.LayoutParams p = new LinearLayout.LayoutParams(dp(250), dp(52));
        p.topMargin = dp(16);
        accueil.addView(b, p);
    }

    private void montrer(boolean laPage, String texte) {
        page.setVisibility(laPage ? View.VISIBLE : View.INVISIBLE);
        accueil.setVisibility(laPage ? View.GONE : View.VISIBLE);
        if (texte != null) message.setText(texte);
    }

    // ------------------------------------------------------------ Relier
    private boolean lireLien(Intent i) {  // alxamz://pc/?h=192.168.1.20:8099&k=...
        Uri u = i == null ? null : i.getData();
        if (u == null || !"alxamz".equals(u.getScheme()) || u.isOpaque()) return false;
        String h = u.getQueryParameter("h"), k = u.getQueryParameter("k");
        i.setData(null);
        return relier(h == null ? "" : h.replace(":" + PORT, ""), k == null ? "" : k);
    }

    private boolean relier(String h, String k) {
        if (!HOTE.matcher(h).matches() || !(k.isEmpty() || CLE.matcher(k).matches())) {
            new AlertDialog.Builder(this).setMessage(R.string.faux).setPositiveButton(android.R.string.ok, null).show();
            return false;
        }
        String avant = memoire.getString("cle", "");
        if (avant.isEmpty() || avant.equals(k)) {
            ouvrir(h, k);
            return true;
        }
        new AlertDialog.Builder(this).setMessage(getString(R.string.remplacer) + "\n" + h).setPositiveButton(R.string.oui, (d, w) -> ouvrir(h, k)).setNegativeButton(R.string.annuler, null).show();
        return false;
    }

    private void adresse() {
        EditText e = new EditText(this);
        e.setHint("192.168.1.20");
        e.setSingleLine(true);
        FrameLayout f = new FrameLayout(this);
        f.setPadding(dp(20), dp(10), dp(20), 0);
        f.addView(e);
        new AlertDialog.Builder(this).setTitle(R.string.adresse).setMessage(R.string.ou).setView(f).setNegativeButton(R.string.annuler, null).setPositiveButton(R.string.relier, (d, w) -> {
            Matcher m = LIEN.matcher(e.getText().toString().trim());
            boolean ok = m.matches();
            relier(ok ? m.group(1) : "", ok && m.group(2) != null ? m.group(2) : "");
        }).show();
    }

    // ------------------------------------------------------------ Retrouver le PC : son adresse change parfois
    private static byte[] hmac(byte[] cle, String texte) throws Exception {
        Mac m = Mac.getInstance("HmacSHA256");
        m.init(new SecretKeySpec(cle, "HmacSHA256"));
        return m.doFinal(texte.getBytes("UTF-8"));
    }

    private static List<String> reseaux() {  // « 192.168.1. »
        List<String> l = new ArrayList<>();
        try {
            for (NetworkInterface n : Collections.list(NetworkInterface.getNetworkInterfaces())) {
                if (n.getName().matches("(rmnet|ccmni|pdp|tun|ppp|r_rmnet|v4-).*")) continue;  // réseau mobile ou VPN : le PC n'y est pas
                for (InetAddress a : Collections.list(n.getInetAddresses())) {
                    String h = a.getHostAddress();
                    if (a instanceof Inet4Address && n.isUp() && h != null && HOTE.matcher(h).matches()) l.add(h.substring(0, h.lastIndexOf('.') + 1));
                }
            }
        } catch (Exception e) {
            // pas de réseau : la liste reste vide
        }
        return l;
    }

    private void chercher() {
        if (cherche) return;
        cherche = true;
        montrer(false, getString(R.string.cherche));
        String cle = memoire.getString("cle", "");
        new Thread(() -> {
            AtomicReference<String> mien = new AtomicReference<>();          // le PC déjà relié
            List<String> autres = Collections.synchronizedList(new ArrayList<>());
            try {
                String attendu = cle.isEmpty() ? "?" : Base64.encodeToString(Arrays.copyOf(hmac(hmac(cle.getBytes("UTF-8"), "signe"), "identite"), 9), Base64.URL_SAFE | Base64.NO_PADDING | Base64.NO_WRAP);
                ExecutorService file = Executors.newFixedThreadPool(48);
                for (String r : reseaux())
                    for (int i = 1; i < 255; i++) {
                        String h = r + i;
                        file.execute(() -> {
                            String id = mien.get() == null ? identite(h) : null;
                            if (attendu.equals(id)) mien.set(h);
                            else if (id != null) autres.add(h);
                        });
                    }
                file.shutdown();
                for (int i = 0; i < 100 && mien.get() == null && !file.awaitTermination(150, TimeUnit.MILLISECONDS); i++) { }
                file.shutdownNow();
            } catch (Exception e) {
                // traité comme « introuvable »
            }
            runOnUiThread(() -> {
                cherche = false;
                if (isFinishing()) return;
                String[] l = autres.toArray(new String[0]);
                if (mien.get() != null) ouvrir(mien.get(), cle);
                else if (l.length == 1) ouvrir(l[0], "");
                else if (l.length > 1) {
                    montrer(false, getString(R.string.aide));
                    new AlertDialog.Builder(this).setTitle(R.string.plusieurs).setItems(l, (d, w) -> ouvrir(l[w], "")).show();
                } else montrer(false, getString(R.string.absent));
            });
        }).start();
    }

    private static String identite(String h) {  // null : pas de PC avec ALXamz à cette adresse
        HttpURLConnection c = null;
        try {
            c = (HttpURLConnection) new URL("http://" + h + ":" + PORT + "/hello").openConnection();
            c.setConnectTimeout(1500);
            c.setReadTimeout(2000);
            byte[] b = new byte[300];
            int n = 0, k;
            try (InputStream s = c.getInputStream()) {
                while (n < b.length && (k = s.read(b, n, b.length - n)) > 0) n += k;
            }
            JSONObject o = new JSONObject(new String(b, 0, n, "UTF-8"));
            return "ALXamz".equals(o.optString("app")) ? o.optString("id") : null;
        } catch (Exception e) {
            return null;
        } finally {
            if (c != null) c.disconnect();
        }
    }

    // ------------------------------------------------------------ Appelé par la page
    private Intent dictee() {
        return new Intent(RecognizerIntent.ACTION_RECOGNIZE_SPEECH).putExtra(RecognizerIntent.EXTRA_LANGUAGE_MODEL, RecognizerIntent.LANGUAGE_MODEL_FREE_FORM).putExtra(RecognizerIntent.EXTRA_LANGUAGE, "fr-FR").putExtra(RecognizerIntent.EXTRA_MAX_RESULTS, 1);
    }

    private class Pont {
        @JavascriptInterface
        public boolean canListen() {
            return dictee().resolveActivity(getPackageManager()) != null;
        }

        @JavascriptInterface
        public void listen() {
            runOnUiThread(() -> {
                try {
                    startActivityForResult(dictee(), DICTEE);
                } catch (Exception e) {
                    entendu("");
                }
            });
        }

        @JavascriptInterface
        public void find() {
            runOnUiThread(Principale.this::chercher);
        }

        @JavascriptInterface
        public void linked(String k) {  // code accepté par le PC : la clé est gardée ici
            if (CLE.matcher(k).matches()) runOnUiThread(() -> memoire.edit().putString("cle", k).apply());
        }
    }

    private void entendu(String t) {
        page.evaluateJavascript("window.heard&&heard(" + JSONObject.quote(t) + ")", null);
    }

    @Override
    protected void onActivityResult(int demande, int res, Intent d) {
        super.onActivityResult(demande, res, d);
        if (demande != DICTEE) return;
        ArrayList<String> l = d == null ? null : d.getStringArrayListExtra(RecognizerIntent.EXTRA_RESULTS);
        entendu(res == RESULT_OK && l != null && !l.isEmpty() ? l.get(0) : "");
    }

    // ------------------------------------------------------------ Touches du téléphone
    private boolean pageVisible() {
        return prete && accueil.getVisibility() != View.VISIBLE;
    }

    @Override
    public boolean dispatchKeyEvent(KeyEvent e) {  // volume du PC
        int c = e.getKeyCode();
        if (pageVisible() && (c == KeyEvent.KEYCODE_VOLUME_UP || c == KeyEvent.KEYCODE_VOLUME_DOWN)) {
            if (e.getAction() == KeyEvent.ACTION_DOWN) page.evaluateJavascript("window.volumeKey&&volumeKey(" + (c == KeyEvent.KEYCODE_VOLUME_UP ? 1 : -1) + ")", null);
            return true;
        }
        return super.dispatchKeyEvent(e);
    }

    @Override
    public void onBackPressed() {  // retour : premier onglet, puis on quitte
        if (!pageVisible()) {
            super.onBackPressed();
            return;
        }
        page.evaluateJavascript("(tab?(go(0),1):0)", r -> {
            if (!"1".equals(r)) moveTaskToBack(true);
        });
    }

    @Override
    protected void onPause() {
        super.onPause();
        page.onPause();
    }

    @Override
    protected void onResume() {
        super.onResume();
        page.onResume();
    }

    @Override
    protected void onDestroy() {
        racine.removeCallbacks(tropLong);
        page.destroy();
        super.onDestroy();
    }
}
