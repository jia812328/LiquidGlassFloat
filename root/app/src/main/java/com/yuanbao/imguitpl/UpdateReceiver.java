package com.yuanbao.imguitpl;

import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;

/**
 * 覆盖安装(pms -r / 文件管理器安装)完成后，系统会给本包发 MY_PACKAGE_REPLACED。
 * 此时旧的 root 后台悬浮窗进程还活着、画着旧版窗口，必须在这里自动换成新 ELF，
 * 用户不用点任何按钮、不用敲任何命令，装完就是新版且不会出现"两个悬浮窗"。
 */
public class UpdateReceiver extends BroadcastReceiver {
    @Override
    public void onReceive(Context context, Intent intent) {
        if (intent == null || !Intent.ACTION_MY_PACKAGE_REPLACED.equals(intent.getAction())) return;
        final PendingResult result = goAsync();
        final Context app = context.getApplicationContext();
        new Thread(new Runnable() {
            @Override public void run() {
                try {
                    // 只在悬浮窗原本就开着时自动重启，避免安装完凭空弹窗
                    if (Bin.isRunning()) {
                        Bin.killOld();
                        Thread.sleep(300);
                        Bin.start(app);
                    }
                } catch (Exception ignored) {
                } finally {
                    result.finish();
                }
            }
        }).start();
    }
}
