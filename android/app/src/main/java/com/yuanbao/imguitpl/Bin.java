package com.yuanbao.imguitpl;

import android.content.Context;

import java.io.File;
import java.io.FileOutputStream;
import java.io.InputStream;

/** 悬浮窗二进制的释放与 root 执行，MainActivity 与 UpdateReceiver 共用。 */
final class Bin {
    static final String DEST = "/data/local/tmp/liquidglass_float";
    // 用 [x] 正则写法，避免 pkill/grep 匹配到 su shell 自己的命令行
    static final String MATCH = "'[l]iquidglass_float'";

    private Bin() {}

    static File extract(Context c) {
        File f = new File(c.getFilesDir(), "liquidglass_float");
        try {
            InputStream in = c.getAssets().open("liquidglass_float");
            FileOutputStream out = new FileOutputStream(f);
            byte[] buf = new byte[65536];
            int n;
            while ((n = in.read(buf)) > 0) out.write(buf, 0, n);
            out.close();
            in.close();
            return f;
        } catch (Exception e) {
            return null;
        }
    }

    static boolean su(String cmd) {
        try {
            Process p = Runtime.getRuntime().exec(new String[]{"su", "-c", cmd});
            return p.waitFor() == 0;
        } catch (Exception e) {
            return false;
        }
    }

    /** 是否已有旧悬浮窗进程在跑 */
    static boolean isRunning() {
        return su("ps -A | grep -q " + MATCH);
    }

    static boolean killOld() {
        return su("pkill -9 -f " + MATCH + "; exit 0");
    }

    /** 用当前 APK 内 assets 的 ELF 重启悬浮窗 */
    static boolean start(Context c) {
        File f = extract(c);
        if (f == null) return false;
        return su("cp " + f.getAbsolutePath() + " " + DEST +
                " && chmod 755 " + DEST +
                " && (nohup " + DEST + " >/dev/null 2>&1 &) && exit 0");
    }
}
