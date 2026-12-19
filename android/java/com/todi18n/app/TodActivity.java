package com.todi18n.app;

import android.app.PendingIntent;
import android.content.Context;
import android.content.Intent;
import android.hardware.usb.UsbConstants;
import android.hardware.usb.UsbDevice;
import android.hardware.usb.UsbDeviceConnection;
import android.hardware.usb.UsbEndpoint;
import android.hardware.usb.UsbInterface;
import android.hardware.usb.UsbManager;
import android.content.pm.PackageInfo;
import android.content.res.AssetManager;
import android.os.Bundle;
import android.util.Log;
import android.view.InputDevice;
import android.view.KeyEvent;
import org.libsdl.app.SDLActivity;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;

/**
 * The whole app is SDL3 plus libmain.so (src/port/tools/play.cpp). Additions (docs/ANDROID-PORT.md): the ISO key, and the USB access for the
 * Keychron key lights (src/port/tools/keychron_hid.h calls keychronOpen / keychronXfer over JNI).
 */
public class TodActivity extends SDLActivity {
    private static final int KEY_102ND = 86;   // evdev: the extra key left of Z on ISO keyboards ("<" on a German one)
    private static final int KEYCHRON_VENDOR = 0x3434, KEYCHRON_PRODUCT = 0x0531;   // C3 Pro 8K
    private static final int RAW_HID_INTERFACE = 1;                                // usage page 0xFF60
    private static final String USB_PERMISSION = "com.todi18n.app.USB_PERMISSION";

    private UsbDeviceConnection keychron;
    private UsbEndpoint keychronIn, keychronOut;
    private boolean permissionAsked;

    /** lang/ and scenes/ are APK assets; they are unpacked into the external files dir, where the game looks for them (play.cpp). */
    @Override
    protected void onCreate(Bundle savedInstanceState) {
        try {
            unpackAssets();
        } catch (Exception e) {
            Log.e("todi18n", "unpacking lang/ and scenes/ failed", e);
        }
        try {
            writeVolumes();
        } catch (Exception e) {
            Log.e("todi18n", "listing the storage volumes failed", e);
        }
        super.onCreate(savedInstanceState);
    }

    /**
     * volumes.txt in the internal files dir: the root of the shared storage and of every removable volume (USB stick, SD card), one per
     * line. The native side looks there for the user's game folder (android_data.cpp); /storage itself cannot be listed by an app.
     */
    private void writeVolumes() throws IOException {
        java.util.LinkedHashSet<String> roots = new java.util.LinkedHashSet<>();
        roots.add(android.os.Environment.getExternalStorageDirectory().getAbsolutePath());
        File[] dirs = getExternalFilesDirs(null);
        if (dirs != null)
            for (File d : dirs) {
                if (d == null) continue;
                String p = d.getAbsolutePath();
                int i = p.indexOf("/Android/data/");
                if (i > 0) roots.add(p.substring(0, i));
            }
        StringBuilder sb = new StringBuilder();
        for (String r : roots) sb.append(r).append('\n');
        try (OutputStream o = new FileOutputStream(new File(getFilesDir(), "volumes.txt"))) { o.write(sb.toString().getBytes()); }
    }

    private android.widget.TextView statusView;

    /** Called from the native start-up (android_data.cpp): a full-screen message while the game data is checked and prepared. */
    public void showStatus(final String text) {
        runOnUiThread(new Runnable() {
            public void run() {
                if (statusView == null) {
                    statusView = new android.widget.TextView(TodActivity.this);
                    statusView.setBackgroundColor(0xFF000000);
                    statusView.setTextColor(0xFFFFFFFF);
                    statusView.setTextSize(28);
                    statusView.setGravity(android.view.Gravity.CENTER);
                    statusView.setPadding(80, 40, 80, 40);
                    addContentView(statusView, new android.view.ViewGroup.LayoutParams(
                        android.view.ViewGroup.LayoutParams.MATCH_PARENT, android.view.ViewGroup.LayoutParams.MATCH_PARENT));
                }
                statusView.setText(text);
                statusView.setVisibility(android.view.View.VISIBLE);
            }
        });
    }

    public void hideStatus() {
        runOnUiThread(new Runnable() {
            public void run() {
                if (statusView != null) statusView.setVisibility(android.view.View.GONE);
            }
        });
    }

    private void unpackAssets() throws Exception {
        File files = getExternalFilesDir(null);
        if (files == null) return;
        PackageInfo info = getPackageManager().getPackageInfo(getPackageName(), 0);
        String stamp = String.valueOf(info.lastUpdateTime);   // changes with every installed APK
        File marker = new File(files, ".assets-stamp");
        if (marker.exists() && stamp.equals(new String(readAll(marker)).trim()) && new File(files, "lang").isDirectory()) return;
        AssetManager am = getAssets();
        for (String top : new String[] {"lang", "scenes"}) copyAsset(am, top, new File(files, top));
        try (OutputStream o = new FileOutputStream(marker)) { o.write(stamp.getBytes()); }
        Log.i("todi18n", "unpacked lang/ and scenes/ into " + files);
    }

    private static void copyAsset(AssetManager am, String path, File dest) throws IOException {
        String[] kids = am.list(path);
        if (kids != null && kids.length > 0) {
            dest.mkdirs();
            for (String k : kids) copyAsset(am, path + "/" + k, new File(dest, k));
            return;
        }
        try (InputStream in = am.open(path); OutputStream out = new FileOutputStream(dest)) {
            byte[] buf = new byte[65536];
            int n;
            while ((n = in.read(buf)) > 0) out.write(buf, 0, n);
        }
    }

    private static byte[] readAll(File f) throws IOException {
        try (InputStream in = new java.io.FileInputStream(f)) {
            java.io.ByteArrayOutputStream b = new java.io.ByteArrayOutputStream();
            byte[] buf = new byte[256];
            int n;
            while ((n = in.read(buf)) > 0) b.write(buf, 0, n);
            return b.toByteArray();
        }
    }

    /**
     * Android's key layout maps the ISO key (evdev 86) and the ordinary backslash (evdev 43) to the same key code, BACKSLASH, so SDL
     * cannot tell them apart and the game never sees its "non-US backslash" key (scancode 100). The raw key number is still on the
     * event: re-send the ISO key as ZENKAKU_HANKAKU, which SDL reports as LANG5 (a Japanese-keyboard key the game has no use for);
     * platform_sdl.cpp turns that back into scancode 100.
     */
    @Override
    public boolean dispatchKeyEvent(KeyEvent event) {
        lastKeyDevice = event.getDeviceId();
        if (event.getScanCode() == KEY_102ND && event.getKeyCode() != KeyEvent.KEYCODE_ZENKAKU_HANKAKU) {
            event = new KeyEvent(event.getDownTime(), event.getEventTime(), event.getAction(), KeyEvent.KEYCODE_ZENKAKU_HANKAKU,
                                 event.getRepeatCount(), event.getMetaState(), event.getDeviceId(), event.getScanCode(),
                                 event.getFlags(), event.getSource());
        }
        return super.dispatchKeyEvent(event);
    }

    /**
     * SDL's Android backend gives every key the same keyboard id, so the two-player setup cannot tell two keyboards apart. The native
     * side asks for the Android device of the key it is handling (the one dispatchKeyEvent saw last) and for its name.
     */
    private static volatile int lastKeyDevice;

    /**
     * SDL's StartTextInput also opens the on-screen keyboard, which then swallows Escape. Text from an attached keyboard reaches SDL
     * without it, so close it again (posted after SDL's own show request, which runs on the same handler).
     */
    public static void hideSoftKeyboard() {
        final SDLActivity a = (SDLActivity) SDLActivity.getContext();
        if (a == null) return;
        a.runOnUiThread(new Runnable() {
            public void run() {
                android.view.inputmethod.InputMethodManager imm =
                    (android.view.inputmethod.InputMethodManager) a.getSystemService(Context.INPUT_METHOD_SERVICE);
                imm.hideSoftInputFromWindow(a.getWindow().getDecorView().getWindowToken(), 0);
            }
        });
    }

    public static int keyboardDevice() { return lastKeyDevice; }

    public static int keyboardCount() {
        int n = 0;
        for (int id : InputDevice.getDeviceIds()) {
            InputDevice d = InputDevice.getDevice(id);
            if (d != null && !d.isVirtual() && d.isEnabled() && d.getKeyboardType() == InputDevice.KEYBOARD_TYPE_ALPHABETIC
                && (d.getSources() & InputDevice.SOURCE_KEYBOARD) == InputDevice.SOURCE_KEYBOARD) ++n;
        }
        return n;
    }

    public static String keyboardName(int id) {
        InputDevice d = InputDevice.getDevice(id);
        return d == null ? "" : d.getName();
    }

    /**
     * Called from the native key light thread until it returns true: finds the Keychron, asks for the USB permission once (the system
     * dialog; "use by default" is offered because of the device filter) and claims its Raw HID interface for the colour commands.
     */
    public synchronized boolean keychronOpen() {
        if (keychron != null) return true;
        UsbManager manager = (UsbManager) getSystemService(Context.USB_SERVICE);
        UsbDevice device = null;
        for (UsbDevice d : manager.getDeviceList().values())
            if (d.getVendorId() == KEYCHRON_VENDOR && d.getProductId() == KEYCHRON_PRODUCT) device = d;
        if (device == null) {
            permissionAsked = false;   // unplugged: ask again when it comes back
            return false;
        }
        if (!manager.hasPermission(device)) {
            if (!permissionAsked) {
                permissionAsked = true;
                Log.i("todi18n", "Keychron: asking for the USB permission");
                manager.requestPermission(device, PendingIntent.getBroadcast(this, 0, new Intent(USB_PERMISSION).setPackage(getPackageName()),
                                                                             PendingIntent.FLAG_UPDATE_CURRENT));
            }
            return false;
        }
        for (int i = 0; i < device.getInterfaceCount(); ++i) {
            UsbInterface intf = device.getInterface(i);
            if (intf.getId() != RAW_HID_INTERFACE || intf.getInterfaceClass() != UsbConstants.USB_CLASS_HID) continue;
            UsbEndpoint in = null, out = null;
            for (int e = 0; e < intf.getEndpointCount(); ++e) {
                UsbEndpoint ep = intf.getEndpoint(e);
                if (ep.getType() != UsbConstants.USB_ENDPOINT_XFER_INT) continue;
                if (ep.getDirection() == UsbConstants.USB_DIR_IN) in = ep; else out = ep;
            }
            if (in == null || out == null) continue;
            UsbDeviceConnection connection = manager.openDevice(device);
            if (connection == null) return false;
            if (!connection.claimInterface(intf, true)) {   // true: detach the kernel's generic HID driver from this interface only
                connection.close();
                Log.w("todi18n", "Keychron: cannot claim the Raw HID interface");
                return false;
            }
            keychron = connection;
            keychronIn = in;
            keychronOut = out;
            Log.i("todi18n", "Keychron: Raw HID interface claimed");
            return true;
        }
        return false;
    }

    /** One 32-byte command and its 32-byte answer; null on an error (the native side then treats the keyboard as not answering). */
    public synchronized byte[] keychronXfer(byte[] command) {
        if (keychron == null || command == null || command.length != 32) return null;
        if (keychron.bulkTransfer(keychronOut, command, 32, 1000) != 32) return null;
        byte[] answer = new byte[32];
        return keychron.bulkTransfer(keychronIn, answer, 32, 1000) == 32 ? answer : null;
    }
}
