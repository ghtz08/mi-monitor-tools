package df.rootmin;

import android.app.job.JobParameters;
import android.app.job.JobService;
import android.util.Log;

public class RecoveryJobService extends JobService {
    private static final String TAG = "dfrootmin";

    @Override
    public boolean onStartJob(JobParameters params) {
        if (!BootReceiver.acquire()) {
            return false;
        }
        Log.i(TAG, "recovery job start");
        new Thread(() -> {
            try {
                BootReceiver.runExploit(getApplicationContext());
            } catch (Throwable t) {
                Log.e(TAG, "recovery job exception", t);
            } finally {
                jobFinished(params, false);
                BootReceiver.release();
            }
        }, "dfroot-job").start();
        return true;
    }

    @Override
    public boolean onStopJob(JobParameters params) {
        return false;
    }
}
