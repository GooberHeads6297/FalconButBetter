package xyz.literaluu.falcon;

import android.app.Activity;
import android.content.ActivityNotFoundException;
import android.content.Intent;
import android.net.Uri;
import android.os.Bundle;
import android.view.View;
import android.view.ViewGroup;
import android.webkit.CookieManager;
import android.webkit.JavascriptInterface;
import android.webkit.WebResourceRequest;
import android.webkit.WebSettings;
import android.webkit.WebView;
import android.webkit.WebViewClient;
import android.widget.FrameLayout;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.nio.charset.StandardCharsets;

/** The launcher: its page in a web view, Microsoft's sign-in page in another, and the native side that does the work (native/launcher_jni.cpp). */
public final class LauncherActivity extends Activity {
    static {
        System.loadLibrary("falcon_launcher");
    }

    private native void nativeStart(byte[] home, byte[] roots);
    private native byte[] nativeMessage(byte[] message);
    private native void nativeSignInDone(byte[] url, byte[] error);

    private FrameLayout root;
    private WebView page;
    private WebView signIn;

    @Override
    protected void onCreate(Bundle saved) {
        super.onCreate(saved);
        root = new FrameLayout(this);
        root.setBackgroundColor(0xff0c0708);
        setContentView(root);
        try {
            nativeStart(utf8(getFilesDir().getAbsolutePath()), utf8(roots(this).getAbsolutePath()));
            page = new WebView(this);
            page.setBackgroundColor(0xff0c0708);
            WebSettings settings = page.getSettings();
            settings.setJavaScriptEnabled(true);
            settings.setDomStorageEnabled(true);
            settings.setUseWideViewPort(true);
            settings.setLoadWithOverviewMode(true);
            page.setWebViewClient(new WebViewClient() {
                @Override
                public boolean shouldOverrideUrlLoading(WebView view, WebResourceRequest request) {
                    return true;  // the page never leaves itself
                }
            });
            page.addJavascriptInterface(new Object() {
                @JavascriptInterface
                public void post(String message) {
                    runOnUiThread(() -> answer(new String(nativeMessage(utf8(message)), StandardCharsets.UTF_8)));
                }
            }, "FalconHost");
            root.addView(page);
            page.loadDataWithBaseURL("https://falcon.invalid/", launcherPage(), "text/html", "utf-8", null);
        } catch (IOException e) {
            throw new IllegalStateException("the app's own files are missing", e);
        }
    }

    // The page was made for a desktop window: it is laid out 1000 units wide and scaled to the screen, and it finds the host under the names WebView2 gives it.
    private String launcherPage() throws IOException {
        ByteArrayOutputStream bytes = new ByteArrayOutputStream();
        try (InputStream in = getAssets().open("launcher.html")) {
            copy(in, bytes);
        }
        String html = bytes.toString("UTF-8");
        String bridge = "<script>(function(){var l=[];window.chrome=window.chrome||{};window.chrome.webview={postMessage:function(m){FalconHost.post(m)},"
                + "addEventListener:function(t,f){l.push(f)}};window.falconReceive=function(m){l.forEach(function(f){f({data:m})})}})();</script>";
        html = html.replace("width=device-width, initial-scale=1.0", "width=1000");
        int head = html.indexOf("<head>");
        return head < 0 ? bridge + html : html.substring(0, head + 6) + bridge + html.substring(head + 6);
    }

    private void answer(String json) {
        if (page != null && !json.isEmpty()) {
            page.evaluateJavascript("window.falconReceive && window.falconReceive(" + org.json.JSONObject.quote(json) + ")", null);
        }
    }

    // ---- called by the native side, from any thread ----

    void emit(byte[] json) {
        String text = new String(json, StandardCharsets.UTF_8);
        runOnUiThread(() -> answer(text));
    }

    void quit(byte[] unused) {
        runOnUiThread(this::finish);
    }

    void openUrl(byte[] url) {
        String address = new String(url, StandardCharsets.UTF_8);
        runOnUiThread(() -> {
            try {
                startActivity(new Intent(Intent.ACTION_VIEW, Uri.parse(address)));
            } catch (ActivityNotFoundException e) {
                // no browser: nothing to open it in
            }
        });
    }

    void beginSignIn(byte[] data) {
        String[] parts = new String(data, StandardCharsets.UTF_8).split("\n", 2);
        runOnUiThread(() -> {
            closeSignIn();
            signIn = new WebView(this);
            signIn.getSettings().setJavaScriptEnabled(true);
            signIn.getSettings().setDomStorageEnabled(true);
            signIn.setWebViewClient(new WebViewClient() {
                private boolean finished(String url) {
                    if (!url.startsWith(parts[1])) return false;
                    closeSignIn();
                    nativeSignInDone(utf8(url), utf8(""));
                    return true;
                }

                @Override
                public boolean shouldOverrideUrlLoading(WebView view, WebResourceRequest request) {
                    return finished(request.getUrl().toString());
                }

                @Override
                public void onPageStarted(WebView view, String url, android.graphics.Bitmap icon) {
                    if (finished(url)) view.stopLoading();
                }
            });
            root.addView(signIn, new FrameLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
            signIn.requestFocus(View.FOCUS_DOWN);
            signIn.loadUrl(parts[0]);
        });
    }

    void endSignIn(byte[] unused) {
        runOnUiThread(this::closeSignIn);
    }

    void startGame(byte[] data) {
        String[] lines = new String(data, StandardCharsets.UTF_8).split("\n", -1);
        String[] arguments = new String[lines.length - 1];
        System.arraycopy(lines, 1, arguments, 0, arguments.length);
        CookieManager.getInstance().flush();
        runOnUiThread(() -> startActivity(new Intent(this, GameActivity.class).putExtra("token", lines[0]).putExtra("arguments", arguments)));
    }

    private void closeSignIn() {
        if (signIn == null) return;
        root.removeView(signIn);
        signIn.destroy();
        signIn = null;
    }

    @Override
    @SuppressWarnings("deprecation")
    public void onBackPressed() {
        if (signIn != null && signIn.canGoBack()) {
            signIn.goBack();
        } else if (signIn != null) {
            closeSignIn();
            nativeSignInDone(utf8(""), utf8("cancelled"));
        } else {
            super.onBackPressed();
        }
    }

    static byte[] utf8(String text) {
        return text.getBytes(StandardCharsets.UTF_8);
    }

    /** The certificates the native side checks servers against, put where it can read them as a file. */
    static File roots(Activity activity) throws IOException {
        File file = new File(activity.getFilesDir(), "cacert.pem");
        try (InputStream in = activity.getAssets().open("cacert.pem"); OutputStream out = new FileOutputStream(file)) {
            copy(in, out);
        }
        return file;
    }

    private static void copy(InputStream in, OutputStream out) throws IOException {
        byte[] buffer = new byte[65536];
        for (int n = in.read(buffer); n > 0; n = in.read(buffer)) out.write(buffer, 0, n);
    }
}
