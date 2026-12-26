package com.yuanbao.imguitpl;

import android.app.Activity;
import android.os.Bundle;
import android.view.View;
import android.widget.Toast;

/**
 * 极简主页：只做两件事——开启 / 关闭悬浮窗。
 * 覆盖安装后由 UpdateReceiver 自动把运行中的悬浮窗换成新版，这里无需任何额外操作。
 */
public class MainActivity extends Activity {

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        hideSystemBars();
        setContentView(R.layout.activity_main);

        findViewById(R.id.btnStart).setOnClickListener(new View.OnClickListener() {
            @Override public void onClick(View v) { startFloat(); }
        });
        findViewById(R.id.btnClose).setOnClickListener(new View.OnClickListener() {
            @Override public void onClick(View v) { closeFloat(); }
        });
    }

    private void startFloat() {
        new Thread(new Runnable() {
            @Override public void run() {
                // 先清掉可能残留的旧进程，再用当前 APK 的 ELF 启动
                Bin.killOld();
                try { Thread.sleep(300); } catch (InterruptedException ignored) {}
                final boolean ok = Bin.start(MainActivity.this);
                runOnUiThread(new Runnable() {
                    @Override public void run() {
                        Toast.makeText(MainActivity.this,
                                ok ? R.string.started : R.string.no_root,
                                Toast.LENGTH_SHORT).show();
                    }
                });
            }
        }).start();
    }

    private void closeFloat() {
        new Thread(new Runnable() {
            @Override public void run() {
                final boolean ok = Bin.killOld();
                runOnUiThread(new Runnable() {
                    @Override public void run() {
                        Toast.makeText(MainActivity.this,
                                ok ? R.string.closed : R.string.not_running,
                                Toast.LENGTH_SHORT).show();
                    }
                });
            }
        }).start();
    }

    private void hideSystemBars() {
        try {
            if (android.os.Build.VERSION.SDK_INT >= android.os.Build.VERSION_CODES.R) {
                android.view.WindowInsetsController ctrl = getWindow().getInsetsController();
                if (ctrl != null) {
                    ctrl.hide(android.view.WindowInsets.Type.statusBars() | android.view.WindowInsets.Type.navigationBars());
                    ctrl.setSystemBarsBehavior(android.view.WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
                }
            } else {
                getWindow().getDecorView().setSystemUiVisibility(
                        android.view.View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY
                                | android.view.View.SYSTEM_UI_FLAG_LAYOUT_STABLE
                                | android.view.View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION
                                | android.view.View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
                                | android.view.View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
                                | android.view.View.SYSTEM_UI_FLAG_FULLSCREEN);
            }
        } catch (Throwable ignored) {}
    }

    @Override
    public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        if (hasFocus) hideSystemBars();
    }

}
