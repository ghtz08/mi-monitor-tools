package df.rootmin;

import android.service.notification.NotificationListenerService;
import android.util.Log;

import java.io.File;
import java.util.concurrent.TimeUnit;
import java.util.concurrent.atomic.AtomicBoolean;

public class RecoveryListener extends NotificationListenerService {
    private static final String TAG = "dfrootmin";
    private static final int MAX_ATTEMPTS = 4;
    private static final long RETRY_DELAY_MS = 30_000L;
    private static final AtomicBoolean sWorkerRunning = new AtomicBoolean(false);

    private static boolean rootMarkerPresent() {
        return new File("/dev/df4").exists();
    }

    @Override
    public void onListenerConnected() {
        Log.i(TAG, "notification listener connected");
        try {
            BootReceiver.scheduleJob(getApplicationContext());
        } catch (Throwable t) {
            Log.e(TAG, "notification listener schedule job failed", t);
        }
        if (!sWorkerRunning.compareAndSet(false, true)) {
            Log.i(TAG, "notification listener retry worker already running");
            return;
        }
        new Thread(() -> {
            try {
                for (int attempt = 1; attempt <= MAX_ATTEMPTS; attempt++) {
                    if (rootMarkerPresent()) {
                        Log.i(TAG, "root marker already present; stopping retries");
                        return;
                    }
                    boolean acquired = false;
                    for (int wait = 0; wait < 20; wait++) {
                        if (rootMarkerPresent()) {
                            Log.i(TAG, "root marker appeared while waiting");
                            return;
                        }
                        if (BootReceiver.acquire()) {
                            acquired = true;
                            break;
                        }
                        TimeUnit.SECONDS.sleep(3);
                    }
                    if (!acquired) {
                        Log.i(TAG, "recovery still owned by another trigger; leaving job fallback");
                        return;
                    }
                    try {
                        Log.i(TAG, "notification listener attempt " + attempt
                                + "/" + MAX_ATTEMPTS);
                        BootReceiver.runExploit(getApplicationContext());
                    } catch (Throwable t) {
                        Log.e(TAG, "notification listener exception", t);
                    } finally {
                        BootReceiver.release();
                    }
                    if (rootMarkerPresent()) {
                        Log.i(TAG, "root marker present after attempt " + attempt);
                        return;
                    }
                    if (attempt < MAX_ATTEMPTS) {
                        Log.i(TAG, "root marker absent; retrying in "
                                + (RETRY_DELAY_MS / 1000) + "s");
                        TimeUnit.MILLISECONDS.sleep(RETRY_DELAY_MS);
                    }
                }
                Log.i(TAG, "notification listener retries exhausted without /dev/df4");
            } catch (InterruptedException e) {
                Thread.currentThread().interrupt();
                Log.i(TAG, "notification listener retry interrupted");
            } finally {
                sWorkerRunning.set(false);
            }
        }, "dfroot-nls").start();
    }
}
