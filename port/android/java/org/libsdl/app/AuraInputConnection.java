package org.libsdl.app;

import android.text.Editable;
import android.text.Selection;
import android.view.KeyEvent;
import android.view.View;

// The on-screen keyboard's text, as SDL's SDLInputConnection but with its copy of the text (the Editable
// the keyboard reads back) always the same as what the game got. SDL's sends a Backspace for a deletion and
// leaves the copy as it was, and a Return or Backspace the keyboard sends as a key never reaches the copy:
// after a double space (one space deleted, ". " put in) or a new line the keyboard went on from a text the
// game didn't have. In SDL's package for its package-private class; SDL's files stay as they are.
class AuraInputConnection extends SDLInputConnection {
    AuraInputConnection(View view, boolean fullEditor) {
        super(view, fullEditor);
    }

    // What a text field does with the keyboard's Return and Backspace keys.
    @Override
    public boolean sendKeyEvent(KeyEvent event) {
        int key = event.getKeyCode();
        if (key != KeyEvent.KEYCODE_ENTER && key != KeyEvent.KEYCODE_DEL) {
            return super.sendKeyEvent(event);
        }
        if (event.getAction() == KeyEvent.ACTION_DOWN) {
            if (key == KeyEvent.KEYCODE_ENTER) {
                finishComposingText();
                commitText("\n", 1);
            } else {
                backspace();
            }
        }
        return true;
    }

    // The text around the cursor, outside what is being composed (BaseInputConnection's rule).
    @Override
    public boolean deleteSurroundingText(int before, int after) {
        Editable text = getEditable();
        if (text == null) {
            return false;
        }
        int[] kept = kept(text);
        int from = Math.max(0, kept[0] - Math.max(0, before));
        int to = Math.min(text.length(), kept[1] + Math.max(0, after));
        int more = Math.max(0, before) - (kept[0] - from);
        text.delete(kept[1], to);
        text.delete(from, kept[0]);
        updateText();
        // Text the box had before the keyboard opened isn't in the copy: those go straight to the game.
        for (; more > 0 && text.length() == 0; more--) {
            nativeGenerateScancodeForUnichar('\b');
        }
        return true;
    }

    @Override
    public boolean deleteSurroundingTextInCodePoints(int before, int after) {
        Editable text = getEditable();
        if (text == null) {
            return false;
        }
        int[] kept = kept(text);
        int from = kept[0], to = kept[1];
        for (; before > 0 && from > 0; before--) {
            from -= Character.charCount(Character.codePointBefore(text, from));
        }
        for (; after > 0 && to < text.length(); after--) {
            to += Character.charCount(Character.codePointAt(text, to));
        }
        return deleteSurroundingText(kept[0] - from + Math.max(0, before), to - kept[1]);
    }

    private int[] kept(Editable text) {
        int a = Math.max(0, Selection.getSelectionStart(text)), b = Math.max(0, Selection.getSelectionEnd(text));
        int from = Math.min(a, b), to = Math.max(a, b);
        int start = getComposingSpanStart(text), end = getComposingSpanEnd(text);
        if (start >= 0 && end >= 0) {
            from = Math.min(from, Math.min(start, end));
            to = Math.max(to, Math.max(start, end));
        }
        return new int[] { from, to };
    }

    private void backspace() {
        Editable text = getEditable();
        if (text == null) {
            return;
        }
        int a = Math.max(0, Selection.getSelectionStart(text)), b = Math.max(0, Selection.getSelectionEnd(text));
        int from = Math.min(a, b), to = Math.max(a, b);
        if (from == to && from > 0) {
            from -= Character.charCount(Character.codePointBefore(text, from));
        }
        if (from == to) {
            if (text.length() == 0) {
                nativeGenerateScancodeForUnichar('\b');
            }
            return;
        }
        text.delete(from, to);
        updateText();
    }

    // The game's text (what it was sent so far) made the copy's: Backspaces back to where they part, then
    // the rest. A new line goes as the Return key alone, each part between as text: SDL drops a text that
    // starts with one, and one that has one later came out as two.
    @Override
    protected void updateText() {
        Editable content = getEditable();
        if (content == null) {
            return;
        }
        String now = content.toString(), was = mCommittedText;
        mCommittedText = now;
        int same = 0;
        while (same < now.length() && same < was.length() && now.codePointAt(same) == was.codePointAt(same)) {
            same += Character.charCount(now.codePointAt(same));
        }
        for (int i = same; i < was.length(); i += Character.charCount(was.codePointAt(i))) {
            nativeGenerateScancodeForUnichar('\b');
        }
        // (a key of a real keyboard: its own event goes to the game)
        boolean keys = !SDLActivity.dispatchingKeyEvent();
        for (int i = same; i < now.length();) {
            if (now.charAt(i) == '\n') {
                i++;
                if (keys) {
                    if (SDLActivity.onNativeSoftReturnKey()) {
                        return;
                    }
                    nativeGenerateScancodeForUnichar('\n');
                }
                continue;
            }
            int end = now.indexOf('\n', i);
            if (end < 0) {
                end = now.length();
            }
            for (int k = i; keys && k < end; k++) {
                char c = now.charAt(k);
                if (c > 0 && c < 128) {
                    nativeGenerateScancodeForUnichar(c);
                }
            }
            nativeCommitText(now.substring(i, end), 0);
            i = end;
        }
    }
}
