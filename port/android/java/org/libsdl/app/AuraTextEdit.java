package org.libsdl.app;

import android.content.Context;
import android.view.inputmethod.EditorInfo;
import android.view.inputmethod.InputConnection;

// SDL's invisible text view, with AuraInputConnection for the keyboard. AuraActivity puts it where SDL
// would make its own.
public class AuraTextEdit extends SDLDummyEdit {
    public AuraTextEdit(Context context) {
        super(context);
        // A controller's sticks and triggers go to the view with the focus, and SDL listens on its surface
        // only. A keyboard that closes by itself (Circle does it in some) leaves the focus here.
        setOnGenericMotionListener(SDLActivity.getMotionListener());
    }

    @Override
    public InputConnection onCreateInputConnection(EditorInfo info) {
        super.onCreateInputConnection(info); // (the keyboard's options)
        ic = new AuraInputConnection(this, true);
        return ic;
    }
}
