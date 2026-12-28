package com.pangames.kord;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.RectF;
import android.view.MotionEvent;
import android.view.View;

/**
 * Multi-touch flat-screen HUD + Server-Safe Secret Self-FX Menu + Reconnect button for Kord.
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

    private static final class FxItem {
        final String label;
        final int bit;
        final RectF rect = new RectF();

        FxItem(String label, int bit) {
            this.label = label;
            this.bit = bit;
        }
    }

    private final float dp;

    private final Paint pBg = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint pStroke = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint pActive = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint pKnob = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint pText = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint pSmallText = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint pTitleText = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint pCross = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint pCrossOut = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint pPanelBg = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint pFxOn = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint pFxOff = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint pResetBg = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint pReconBg = new Paint(Paint.ANTI_ALIAS_FLAG);

    // Joystick state
    private float joyBaseX, joyBaseY, joyRadius, joyKnobRadius;
    private float joyCurBaseX, joyCurBaseY;
    private float joyKnobX, joyKnobY;
    private int joyPointerId = -1;

    // Look drag state
    private int lookPointerId = -1;
    private float lookLastX, lookLastY;
    private int sensLevel = 1;
    private static final float[] SENS_VALUES = { 0.14f, 0.24f, 0.38f };
    private static final String[] SENS_LABELS = { "S:1", "S:2", "S:3" };

    // Action buttons
    private final CircleBtn btnJump  = new CircleBtn("JUMP",   KordBridge.BTN_JUMP,   false);
    private final CircleBtn btnRGrab = new CircleBtn("R-GRAB", KordBridge.BTN_RHAND,  false);
    private final CircleBtn btnLGrab = new CircleBtn("L-GRAB", KordBridge.BTN_LHAND,  false);
    private final CircleBtn btnRun   = new CircleBtn("RUN",    KordBridge.BTN_SPRINT, true);
    private final CircleBtn btnMenu  = new CircleBtn("MENU",   KordBridge.BTN_MENU,   false);
    private final CircleBtn[] actionBtns = { btnJump, btnRGrab, btnLGrab, btnRun, btnMenu };

    // Top-left utility pills
    private final RectF rectHudToggle = new RectF();
    private final RectF rectSens = new RectF();
    private final RectF rectSecret = new RectF();
    private final RectF rectReconTop = new RectF();
    private boolean hudVisible = true;

    // Secret FX menu state
    private boolean secretOpen = false;
    private int fxMask = 0;
    private final RectF rectPanel = new RectF();
    private final RectF rectPanelClose = new RectF();
    private final RectF rectPanelReset = new RectF();
    private final RectF rectPanelRecon = new RectF();

    private final FxItem[] fxItems = new FxItem[] {
        new FxItem("Head 180",    KordBridge.FX_HEAD_180),
        new FxItem("Head Flip",   KordBridge.FX_HEAD_UPSIDE),
        new FxItem("Exorcist",    KordBridge.FX_HEAD_SPIN),
        new FxItem("Neck Break",  KordBridge.FX_NECK_BREAK),
        new FxItem("Bobblehead",  KordBridge.FX_BOBBLEHEAD),
        new FxItem("Twisted",     KordBridge.FX_TWISTED_ARMS),
        new FxItem("Helicopter",  KordBridge.FX_HELICOPTER),
        new FxItem("T-Pose",      KordBridge.FX_TPOSE),
        new FxItem("Naruto Run",  KordBridge.FX_NARUTO_RUN),
        new FxItem("Wave",        KordBridge.FX_WAVE),
        new FxItem("Clap",        KordBridge.FX_CLAP),
        new FxItem("Panic Flail", KordBridge.FX_FLAIL),
        new FxItem("Dance",       KordBridge.FX_DANCE),
        new FxItem("Spin Body",   KordBridge.FX_SPIN_BODY),
        new FxItem("Glitch",      KordBridge.FX_GLITCH),
        new FxItem("Selfie Cam",  KordBridge.FX_SELFIE_CAM),
        new FxItem("3rd Person",  KordBridge.FX_THIRD_PERSON),
        new FxItem("Invert Cam",  KordBridge.FX_INVERT_CAM),
    };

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

        pSmallText.setColor(0xFFFFFFFF);
        pSmallText.setTextAlign(Paint.Align.CENTER);
        pSmallText.setTextSize(11.0f * dp);
        pSmallText.setFakeBoldText(true);

        pTitleText.setColor(0xFFE0B3FF);
        pTitleText.setTextAlign(Paint.Align.LEFT);
        pTitleText.setTextSize(13.0f * dp);
        pTitleText.setFakeBoldText(true);

        pCross.setStyle(Paint.Style.FILL);
        pCross.setColor(0xDDFFFFFF);

        pCrossOut.setStyle(Paint.Style.STROKE);
        pCrossOut.setStrokeWidth(1.5f * dp);
        pCrossOut.setColor(0xAA000000);

        pPanelBg.setStyle(Paint.Style.FILL);
        pPanelBg.setColor(0xCC12101C);

        pFxOn.setStyle(Paint.Style.FILL);
        pFxOn.setColor(0xCC9B30FF);

        pFxOff.setStyle(Paint.Style.FILL);
        pFxOff.setColor(0xAA232636);

        pResetBg.setStyle(Paint.Style.FILL);
        pResetBg.setColor(0xCCB82E3A);

        pReconBg.setStyle(Paint.Style.FILL);
        pReconBg.setColor(0xCC1E7898);

        setClickable(true);
        setFocusable(false);
    }

    @Override
    protected void onSizeChanged(int w, int h, int oldw, int oldh) {
        super.onSizeChanged(w, h, oldw, oldh);
        float margin = 22f * dp;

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

        // Top-left utility pills: [HUD] [S:2] [★ FX] [RECON]
        float pillH = 28f * dp;
        float pillW = 50f * dp;
        float gap = 8f * dp;
        rectHudToggle.set(margin, margin, margin + pillW, margin + pillH);
        rectSens.set(rectHudToggle.right + gap, margin, rectHudToggle.right + gap + pillW, margin + pillH);
        rectSecret.set(rectSens.right + gap, margin, rectSens.right + gap + 56f * dp, margin + pillH);
        rectReconTop.set(rectSecret.right + gap, margin, rectSecret.right + gap + 64f * dp, margin + pillH);

        // Secret Menu 3-column drawer
        float panelW = Math.min(w * 0.56f, 400f * dp);
        float panelH = Math.min(h - margin * 2f - pillH - 12f * dp, 300f * dp);
        float pLeft = margin;
        float pTop = margin + pillH + 10f * dp;
        rectPanel.set(pLeft, pTop, pLeft + panelW, pTop + panelH);

        float pad = 10f * dp;
        float hdrH = 26f * dp;
        rectPanelClose.set(rectPanel.right - pad - 28f * dp, rectPanel.top + 6f * dp,
                           rectPanel.right - pad, rectPanel.top + 6f * dp + hdrH);
        rectPanelReset.set(rectPanelClose.left - 6f * dp - 58f * dp, rectPanel.top + 6f * dp,
                           rectPanelClose.left - 6f * dp, rectPanel.top + 6f * dp + hdrH);
        rectPanelRecon.set(rectPanelReset.left - 6f * dp - 62f * dp, rectPanel.top + 6f * dp,
                           rectPanelReset.left - 6f * dp, rectPanel.top + 6f * dp + hdrH);

        int cols = 3;
        int rows = (fxItems.length + cols - 1) / cols;
        float gridTop = rectPanel.top + hdrH + 14f * dp;
        float gridH = rectPanel.bottom - pad - gridTop;
        float gridW = rectPanel.width() - pad * 2f;
        float cellGap = 6f * dp;
        float cellW = (gridW - cellGap * (cols - 1)) / cols;
        float cellH = (gridH - cellGap * (rows - 1)) / rows;

        for (int i = 0; i < fxItems.length; i++) {
            int r = i / cols;
            int c = i % cols;
            float l = rectPanel.left + pad + c * (cellW + cellGap);
            float t = gridTop + r * (cellH + cellGap);
            fxItems[i].rect.set(l, t, l + cellW, t + cellH);
        }
    }

    private void syncButtons() {
        int mask = 0;
        for (CircleBtn b : actionBtns) {
            if (b.active) mask |= b.bit;
        }
        KordBridge.setButtons(mask);
    }

    private void toggleFx(int bit) {
        if ((fxMask & bit) != 0) {
            fxMask &= ~bit;
        } else {
            if (bit == KordBridge.FX_SELFIE_CAM) fxMask &= ~KordBridge.FX_THIRD_PERSON;
            if (bit == KordBridge.FX_THIRD_PERSON) fxMask &= ~KordBridge.FX_SELFIE_CAM;
            fxMask |= bit;
        }
        KordBridge.setFxMask(fxMask);
    }

    private void doReconnect() {
        fxMask = 0;
        KordBridge.reconnect();
        invalidate();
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
                if (rectHudToggle.contains(x, y)) {
                    hudVisible = !hudVisible;
                    if (!hudVisible) secretOpen = false;
                    invalidate();
                    return true;
                }
                if (hudVisible && rectSens.contains(x, y)) {
                    sensLevel = (sensLevel + 1) % SENS_VALUES.length;
                    invalidate();
                    return true;
                }
                if (hudVisible && rectSecret.contains(x, y)) {
                    secretOpen = !secretOpen;
                    invalidate();
                    return true;
                }
                if (hudVisible && rectReconTop.contains(x, y)) {
                    doReconnect();
                    return true;
                }

                if (hudVisible && secretOpen && rectPanel.contains(x, y)) {
                    if (rectPanelClose.contains(x, y)) {
                        secretOpen = false;
                        invalidate();
                        return true;
                    }
                    if (rectPanelReset.contains(x, y)) {
                        fxMask = 0;
                        KordBridge.setFxMask(0);
                        invalidate();
                        return true;
                    }
                    if (rectPanelRecon.contains(x, y)) {
                        doReconnect();
                        return true;
                    }
                    for (FxItem item : fxItems) {
                        if (item.rect.contains(x, y)) {
                            toggleFx(item.bit);
                            invalidate();
                            return true;
                        }
                    }
                    return true;
                }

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

                if (joyPointerId == -1 && x < getWidth() * 0.42f && y > getHeight() * 0.22f
                        && !(secretOpen && rectPanel.contains(x, y))) {
                    joyPointerId = pid;
                    joyCurBaseX = Math.max(joyRadius + 8f * dp, Math.min(x, getWidth() * 0.38f));
                    joyCurBaseY = Math.max(getHeight() * 0.35f, Math.min(y, getHeight() - joyRadius - 8f * dp));
                    joyKnobX = joyCurBaseX;
                    joyKnobY = joyCurBaseY;
                    KordBridge.setMove(0f, 0f);
                    invalidate();
                    return true;
                }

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
                        float ny = -dy / maxR;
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

    private void drawPill(Canvas c, RectF r, String text, Paint fill, Paint textPaint) {
        c.drawRoundRect(r, 9f * dp, 9f * dp, fill);
        c.drawRoundRect(r, 9f * dp, 9f * dp, pStroke);
        float ty = r.centerY() - (textPaint.descent() + textPaint.ascent()) * 0.5f;
        c.drawText(text, r.centerX(), ty, textPaint);
    }

    @Override
    protected void onDraw(Canvas canvas) {
        super.onDraw(canvas);

        drawPill(canvas, rectHudToggle, hudVisible ? "HUD" : "SHOW", pBg, pText);
        if (!hudVisible) return;

        drawPill(canvas, rectSens, SENS_LABELS[sensLevel], pBg, pText);
        drawPill(canvas, rectSecret, fxMask != 0 ? "★ FX*" : "★ FX",
                (secretOpen || fxMask != 0) ? pFxOn : pBg, pText);
        drawPill(canvas, rectReconTop, "RECON", pReconBg, pSmallText);

        // Center crosshair dot
        float cx = getWidth() * 0.5f;
        float cy = getHeight() * 0.5f;
        canvas.drawCircle(cx, cy, 3.2f * dp, pCrossOut);
        canvas.drawCircle(cx, cy, 2.5f * dp, pCross);

        if (!secretOpen) {
            canvas.drawCircle(joyCurBaseX, joyCurBaseY, joyRadius, pBg);
            canvas.drawCircle(joyCurBaseX, joyCurBaseY, joyRadius, pStroke);
            canvas.drawCircle(joyKnobX, joyKnobY, joyKnobRadius, pKnob);
        }

        for (CircleBtn b : actionBtns) {
            canvas.drawCircle(b.cx, b.cy, b.r, b.active ? pActive : pBg);
            canvas.drawCircle(b.cx, b.cy, b.r, pStroke);
            float ty = b.cy - (pText.descent() + pText.ascent()) * 0.5f;
            canvas.drawText(b.label, b.cx, ty, pText);
        }

        if (secretOpen) {
            canvas.drawRoundRect(rectPanel, 14f * dp, 14f * dp, pPanelBg);
            canvas.drawRoundRect(rectPanel, 14f * dp, 14f * dp, pStroke);

            float titleY = rectPanel.top + 23f * dp;
            canvas.drawText("★ SECRET FX (SAFE)", rectPanel.left + 12f * dp, titleY, pTitleText);
            drawPill(canvas, rectPanelRecon, "RECON", pReconBg, pSmallText);
            drawPill(canvas, rectPanelReset, "RESET", pResetBg, pSmallText);
            drawPill(canvas, rectPanelClose, "X", pBg, pSmallText);

            for (FxItem item : fxItems) {
                boolean on = (fxMask & item.bit) != 0;
                drawPill(canvas, item.rect, item.label, on ? pFxOn : pFxOff, pSmallText);
            }
        }
    }
}
