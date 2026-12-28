package com.pangames.kord;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.RectF;
import android.view.MotionEvent;
import android.view.View;

/**
 * Ergonomic multi-touch flat-screen HUD overlay for Kord.
 *
 * Controls:
 *  - Bottom-left area: floating/anchored virtual joystick (walk/strafe)
 *  - Right half empty space: touch drag to look around (yaw + pitch)
 *  - JUMP: jump / tap facing wall to Gorilla-climb
 *  - R-GRAB / L-GRAB: reach virtual hand to center crosshair + Grip + Trigger
 *  - RUN: toggle sprint + higher jump
 *  - MENU: pulses LeftHand MenuButton (PlayerList / room menu)
 *  - HUD / SENS: toggle HUD visibility and cycle look sensitivity
 */
public final class KordHudView extends View {
    private static final class CircleBtn {
        final String label;
        final int bit;
        final boolean toggle;
        float cx, cy, r;
        int pointerId = -1;
        boolean active = false;

        CircleBtn(String label, int bit, boolean toggle) {
            this.label = label;
            this.bit = bit;
            this.toggle = toggle;
        }

        boolean hit(float x, float y) {
            float dx = x - cx;
            float dy = y - cy;
            return (dx * dx + dy * dy) <= (r * 1.15f) * (r * 1.15f);
        }
    }

    private final float dp;

    private final Paint pBg = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint pStroke = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint pActive = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint pKnob = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint pText = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint pCross = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint pCrossOut = new Paint(Paint.ANTI_ALIAS_FLAG);

    // Joystick state
    private float joyBaseX, joyBaseY, joyRadius, joyKnobRadius;
    private float joyCurBaseX, joyCurBaseY;
    private float joyKnobX, joyKnobY;
    private int joyPointerId = -1;

    // Look drag state
    private int lookPointerId = -1;
    private float lookLastX, lookLastY;
    private int sensLevel = 1; // 0=low, 1=med, 2=high
    private static final float[] SENS_VALUES = { 0.14f, 0.24f, 0.38f };
    private static final String[] SENS_LABELS = { "S:1", "S:2", "S:3" };

    // Action buttons
    private final CircleBtn btnJump  = new CircleBtn("JUMP",   KordBridge.BTN_JUMP,   false);
    private final CircleBtn btnRGrab = new CircleBtn("R-GRAB", KordBridge.BTN_RHAND,  false);
    private final CircleBtn btnLGrab = new CircleBtn("L-GRAB", KordBridge.BTN_LHAND,  false);
    private final CircleBtn btnRun   = new CircleBtn("RUN",    KordBridge.BTN_SPRINT, true);
    private final CircleBtn btnMenu  = new CircleBtn("MENU",   KordBridge.BTN_MENU,   false);
    private final CircleBtn[] actionBtns = { btnJump, btnRGrab, btnLGrab, btnRun, btnMenu };

    // Utility top-left pills
    private final RectF rectHudToggle = new RectF();
    private final RectF rectSens = new RectF();
    private boolean hudVisible = true;

    public KordHudView(Context context) {
        super(context);
        dp = context.getResources().getDisplayMetrics().density;

        pBg.setStyle(Paint.Style.FILL);
        pBg.setColor(0x7812161E);

        pStroke.setStyle(Paint.Style.STROKE);
        pStroke.setStrokeWidth(2.0f * dp);
        pStroke.setColor(0xAAFFFFFF);

        pActive.setStyle(Paint.Style.FILL);
        pActive.setColor(0xAA34C759);

        pKnob.setStyle(Paint.Style.FILL);
        pKnob.setColor(0xCCFFFFFF);

        pText.setColor(0xFFFFFFFF);
        pText.setTextAlign(Paint.Align.CENTER);
        pText.setTextSize(12.5f * dp);
        pText.setFakeBoldText(true);

        pCross.setStyle(Paint.Style.FILL);
        pCross.setColor(0xDDFFFFFF);

        pCrossOut.setStyle(Paint.Style.STROKE);
        pCrossOut.setStrokeWidth(1.5f * dp);
        pCrossOut.setColor(0xAA000000);

        setClickable(true);
        setFocusable(false);
    }

    @Override
    protected void onSizeChanged(int w, int h, int oldw, int oldh) {
        super.onSizeChanged(w, h, oldw, oldh);
        float margin = 24f * dp;

        // Left joystick
        joyRadius = Math.min(h * 0.19f, 74f * dp);
        joyKnobRadius = joyRadius * 0.42f;
        joyBaseX = margin + joyRadius + 18f * dp;
        joyBaseY = h - margin - joyRadius - 10f * dp;
        if (joyPointerId == -1) {
            joyCurBaseX = joyBaseX;
            joyCurBaseY = joyBaseY;
            joyKnobX = joyBaseX;
            joyKnobY = joyBaseY;
        }

        // Right-side ergonomic cluster
        float rBig = 36f * dp;
        float rMed = 31f * dp;
        float rSmall = 25f * dp;

        btnJump.r  = rBig;
        btnJump.cx = w - margin - rBig - 8f * dp;
        btnJump.cy = h - margin - rBig - 8f * dp;

        btnRGrab.r  = rMed;
        btnRGrab.cx = btnJump.cx - rBig - rMed - 16f * dp;
        btnRGrab.cy = h - margin - rMed - 12f * dp;

        btnLGrab.r  = rMed;
        btnLGrab.cx = btnRGrab.cx - 8f * dp;
        btnLGrab.cy = btnRGrab.cy - rMed * 2f - 14f * dp;

        btnRun.r  = rSmall;
        btnRun.cx = btnJump.cx + 4f * dp;
        btnRun.cy = btnJump.cy - rBig - rSmall - 18f * dp;

        btnMenu.r  = rSmall;
        btnMenu.cx = w - margin - rSmall;
        btnMenu.cy = margin + rSmall;

        // Top-left utility pills
        float pillH = 28f * dp;
        float pillW = 54f * dp;
        rectHudToggle.set(margin, margin, margin + pillW, margin + pillH);
        rectSens.set(margin + pillW + 10f * dp, margin, margin + pillW * 2f + 10f * dp, margin + pillH);
    }

    private void syncButtons() {
        int mask = 0;
        for (CircleBtn b : actionBtns) {
            if (b.active) mask |= b.bit;
        }
        KordBridge.setButtons(mask);
    }

    @Override
    public boolean onTouchEvent(MotionEvent ev) {
        int action = ev.getActionMasked();
        int idx = ev.getActionIndex();
        int pid = ev.getPointerId(idx);
        float x = ev.getX(idx);
        float y = ev.getY(idx);

        switch (action) {
            case MotionEvent.ACTION_DOWN:
            case MotionEvent.ACTION_POINTER_DOWN: {
                // Top-left HUD toggle always works
                if (rectHudToggle.contains(x, y)) {
                    hudVisible = !hudVisible;
                    invalidate();
                    return true;
                }
                if (hudVisible && rectSens.contains(x, y)) {
                    sensLevel = (sensLevel + 1) % SENS_VALUES.length;
                    invalidate();
                    return true;
                }

                // Check action buttons
                if (hudVisible) {
                    for (CircleBtn b : actionBtns) {
                        if (b.hit(x, y)) {
                            if (b.toggle) {
                                b.active = !b.active;
                            } else {
                                b.pointerId = pid;
                                b.active = true;
                            }
                            syncButtons();
                            invalidate();
                            return true;
                        }
                    }
                }

                // Left 42% of screen -> virtual joystick (floating around touch point)
                if (joyPointerId == -1 && x < getWidth() * 0.42f && y > getHeight() * 0.22f) {
                    joyPointerId = pid;
                    joyCurBaseX = Math.max(joyRadius + 8f * dp, Math.min(x, getWidth() * 0.38f));
                    joyCurBaseY = Math.max(getHeight() * 0.35f, Math.min(y, getHeight() - joyRadius - 8f * dp));
                    joyKnobX = joyCurBaseX;
                    joyKnobY = joyCurBaseY;
                    KordBridge.setMove(0f, 0f);
                    invalidate();
                    return true;
                }

                // Otherwise -> smooth look drag
                if (lookPointerId == -1) {
                    lookPointerId = pid;
                    lookLastX = x;
                    lookLastY = y;
                    return true;
                }
                return true;
            }

            case MotionEvent.ACTION_MOVE: {
                int count = ev.getPointerCount();
                boolean redraw = false;
                for (int i = 0; i < count; i++) {
                    int p = ev.getPointerId(i);
                    float px = ev.getX(i);
                    float py = ev.getY(i);
                    if (p == joyPointerId) {
                        float dx = px - joyCurBaseX;
                        float dy = py - joyCurBaseY;
                        float dist = (float) Math.hypot(dx, dy);
                        float maxR = joyRadius;
                        if (dist > maxR && dist > 0.001f) {
                            dx = dx / dist * maxR;
                            dy = dy / dist * maxR;
                        }
                        joyKnobX = joyCurBaseX + dx;
                        joyKnobY = joyCurBaseY + dy;

                        float nx = dx / maxR;
                        float ny = -dy / maxR; // screen up = forward (+Y)
                        float mag = (float) Math.hypot(nx, ny);
                        if (mag < 0.10f) {
                            KordBridge.setMove(0f, 0f);
                        } else {
                            KordBridge.setMove(nx, ny);
                        }
                        redraw = true;
                    } else if (p == lookPointerId) {
                        float dx = px - lookLastX;
                        float dy = py - lookLastY;
                        lookLastX = px;
                        lookLastY = py;
                        float sens = SENS_VALUES[sensLevel] / dp;
                        // Drag right -> +yaw (turn right); drag down -> +pitch (look down in Unity LH coords)
                        KordBridge.addLook(dx * sens * 2.2f, dy * sens * 1.9f);
                    }
                }
                if (redraw) invalidate();
                return true;
            }

            case MotionEvent.ACTION_UP:
            case MotionEvent.ACTION_POINTER_UP:
            case MotionEvent.ACTION_CANCEL: {
                boolean cancelAll = (action == MotionEvent.ACTION_CANCEL);
                if (cancelAll || pid == joyPointerId) {
                    joyPointerId = -1;
                    joyCurBaseX = joyBaseX;
                    joyCurBaseY = joyBaseY;
                    joyKnobX = joyBaseX;
                    joyKnobY = joyBaseY;
                    KordBridge.setMove(0f, 0f);
                }
                if (cancelAll || pid == lookPointerId) {
                    lookPointerId = -1;
                }
                for (CircleBtn b : actionBtns) {
                    if (!b.toggle && (cancelAll || b.pointerId == pid)) {
                        b.pointerId = -1;
                        b.active = false;
                    }
                }
                syncButtons();
                invalidate();
                return true;
            }
        }
        return true;
    }

    private void drawPill(Canvas c, RectF r, String text, boolean active) {
        c.drawRoundRect(r, 10f * dp, 10f * dp, active ? pActive : pBg);
        c.drawRoundRect(r, 10f * dp, 10f * dp, pStroke);
        float ty = r.centerY() - (pText.descent() + pText.ascent()) * 0.5f;
        c.drawText(text, r.centerX(), ty, pText);
    }

    @Override
    protected void onDraw(Canvas canvas) {
        super.onDraw(canvas);

        // Top-left HUD pill is always drawn subtly so user can always restore HUD
        drawPill(canvas, rectHudToggle, hudVisible ? "HUD" : "SHOW", false);
        if (!hudVisible) return;

        drawPill(canvas, rectSens, SENS_LABELS[sensLevel], false);

        // Center crosshair dot
        float cx = getWidth() * 0.5f;
        float cy = getHeight() * 0.5f;
        canvas.drawCircle(cx, cy, 3.2f * dp, pCrossOut);
        canvas.drawCircle(cx, cy, 2.5f * dp, pCross);

        // Left virtual joystick
        canvas.drawCircle(joyCurBaseX, joyCurBaseY, joyRadius, pBg);
        canvas.drawCircle(joyCurBaseX, joyCurBaseY, joyRadius, pStroke);
        canvas.drawCircle(joyKnobX, joyKnobY, joyKnobRadius, pKnob);

        // Action buttons
        for (CircleBtn b : actionBtns) {
            canvas.drawCircle(b.cx, b.cy, b.r, b.active ? pActive : pBg);
            canvas.drawCircle(b.cx, b.cy, b.r, pStroke);
            float ty = b.cy - (pText.descent() + pText.ascent()) * 0.5f;
            canvas.drawText(b.label, b.cx, ty, pText);
        }
    }
}
