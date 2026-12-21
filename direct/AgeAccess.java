package dev.stillfield.direct;

import android.app.Activity;
import android.os.Handler;
import android.os.Looper;
import com.meta.horizon.platform.ovr.Core;
import com.meta.horizon.platform.ovr.enums.AccountAgeCategory;
import com.meta.horizon.platform.ovr.enums.PlatformInitializeResult;
import com.meta.horizon.platform.ovr.options.PlatformInitializeOptions;
import com.meta.horizon.platform.ovr.requests.UserAgeCategory;

import java.lang.ref.WeakReference;

/** One system age-category query per Activity. The SDK owns the message pump.
 * Until verified, ambient Campfire remains available without a permission dialog.
 * Never persist, export or log an account identifier or an age category.
 */
final class AgeAccess {
    interface Result { void resolved(boolean canTrack); }
    private static final String APP_ID = "4662990610688592";
    private final Handler main = new Handler(Looper.getMainLooper());
    private final WeakReference<Activity> owner;
    private Result callback;
    private boolean started, finished;
    private final Runnable timeout = () -> finish(false);

    AgeAccess(Activity activity, Result result) {
        owner = new WeakReference<>(activity);
        callback = result;
    }

    void start() {
        if (started || finished) return;
        started = true;
        final Activity activity = owner.get();
        if (activity == null || activity.isDestroyed() || activity.isFinishing()) { close(); return; }
        main.postDelayed(timeout, 15000);
        try {
            if (Core.isInitialized()) {
                lookup();
                return;
            }
            Core.asyncInitialize(APP_ID, activity, new PlatformInitializeOptions().enableMessageQueue())
                .onSuccess(init -> main.post(() -> {
                    if (finished) return;
                    if (init == null || init.getResult() != PlatformInitializeResult.Success) finish(false);
                    else lookup();
                }))
                .onError(error -> main.post(() -> finish(false)));
        } catch (RuntimeException | LinkageError e) { finish(false); }
    }

    private void lookup() {
        if (finished) return;
        try {
            UserAgeCategory.get()
                .onSuccess(result -> {
                    AccountAgeCategory age = result == null ? null : result.getAgeCategory();
                    boolean allowed = age == AccountAgeCategory.Ad || age == AccountAgeCategory.Tn;
                    main.post(() -> finish(allowed));
                })
                .onError(error -> main.post(() -> finish(false)));
        } catch (RuntimeException | LinkageError e) { finish(false); }
    }

    private void finish(boolean allow) {
        if (finished) return;
        Activity activity = owner.get();
        Result target = callback;
        close();
        if (target != null && activity != null && !activity.isFinishing() && !activity.isDestroyed())
            target.resolved(allow);
    }

    void close() {
        finished = true;
        main.removeCallbacksAndMessages(null);
        callback = null;
        owner.clear();
    }
}
