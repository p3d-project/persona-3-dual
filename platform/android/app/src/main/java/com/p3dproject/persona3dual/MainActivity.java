package com.p3dproject.persona3dual;

import android.content.res.AssetManager;
import android.os.Bundle;
import android.util.Log;

import org.libsdl.app.SDLActivity;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;

public class MainActivity extends SDLActivity {
    private static final String TAG = "Persona3Dual";

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        extractAssetsIfNeeded();
        super.onCreate(savedInstanceState);
    }

    @Override
    protected String[] getLibraries() {
        return new String[] { "main" };
    }

    private void extractAssetsIfNeeded() {
        File dataRoot = new File(getFilesDir(), "data");
        File marker = new File(dataRoot, ".extracted_v2");
        if (marker.exists()) {
            return;
        }
        Log.i(TAG, "Extracting all game data assets to " + dataRoot.getAbsolutePath());
        AssetManager am = getAssets();
        try {
            String[] rootEntries = am.list("");
            if (rootEntries != null) {
                for (String entry : rootEntries) {
                    if ("images".equals(entry) || "webkit".equals(entry) || "geoid_height_map".equals(entry)) {
                        continue;
                    }
                    copyAssetDirOrFile(am, entry, new File(dataRoot, entry));
                }
            }
            if (!dataRoot.exists()) {
                dataRoot.mkdirs();
            }
            marker.createNewFile();
        } catch (IOException e) {
            Log.e(TAG, "Asset extraction error: " + e.getMessage());
        }
    }

    private void copyAssetDirOrFile(AssetManager am, String assetPath, File dst) {
        try {
            String[] children = am.list(assetPath);
            if (children != null && children.length > 0) {
                if (!dst.exists() && !dst.mkdirs()) {
                    return;
                }
                for (String child : children) {
                    copyAssetDirOrFile(am, assetPath + "/" + child, new File(dst, child));
                }
            } else {
                File parent = dst.getParentFile();
                if (parent != null && !parent.exists()) {
                    parent.mkdirs();
                }
                try (InputStream in = am.open(assetPath);
                     OutputStream out = new FileOutputStream(dst)) {
                    byte[] buf = new byte[16384];
                    int n;
                    while ((n = in.read(buf)) > 0) {
                        out.write(buf, 0, n);
                    }
                }
            }
        } catch (IOException e) {
            Log.w(TAG, "Skipping asset path " + assetPath + ": " + e.getMessage());
        }
    }
}
