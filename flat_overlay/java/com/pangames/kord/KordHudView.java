package com.pangames.kord;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.RectF;
import android.view.MotionEvent;
import android.view.View;

/**
 * Multi-touch HUD for Kord flat-screen Android port:
 * floating joystick, touch look, action controls, Push-to-Talk microphone control,
 * room rejoin, and Emotes & Camera drawer.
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

    // Paints
    private final Paint pBg = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint pBgDim = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint pStroke = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint pStrokeSubtle = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint pActive = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint pMicLive = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint pMicLiveRing = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint pMicMutedBg = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint pMicMutedRing = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint pMicIcon = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint pMicSlash = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint pKnob = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint pText = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint pSmallText = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint pTinyText = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint pTitleText = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint pCross = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint pCrossOut = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint pPanelBg = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint pFxOn = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint pFxOff = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint pResetBg = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint pRejoinBg = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint pPttOnBg = new Paint(Paint.ANTI_ALIAS_FLAG);

    // Reusable rect for vector mic icon
    private final RectF micRect = new RectF();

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
    private static final String[] SENS_LABELS = { "SENS 1", "SENS 2", "SENS 3" };

    // Action buttons
    private final CircleBtn btnJump  = new CircleBtn("JUMP",   KordBridge.BTN_JUMP,   false);
    private final CircleBtn btnRGrab = new CircleBtn("R-GRAB", KordBridge.BTN_RHAND,  false);
    private final CircleBtn btnLGrab = new CircleBtn("L-GRAB", KordBridge.BTN_LHAND,  false);
    private final CircleBtn btnRun   = new CircleBtn("RUN",    KordBridge.BTN_SPRINT, true);
    private final CircleBtn btnMenu  = new CircleBtn("MENU",   KordBridge.BTN_MENU,   false);
    private final CircleBtn[] actionBtns = { btnJump, btnRGrab, btnLGrab, btnRun, btnMenu };

    // Dedicated Push-to-Talk / Mic button
    private float micCx, micCy, micR;
    private int micPointerId = -1;
    private boolean pttMode = true;       // Push-to-Talk enabled by default
    private boolean pttHeld = false;
    private boolean openMicMuted = false;

    // Top-left utility pills
    private final RectF rectHudToggle = new RectF();
    private final RectF rectSens = new RectF();
    private final RectF rectFx = new RectF();
    private final RectF rectRejoin = new RectF();
    private boolean hudVisible = true;

    // Emotes & Camera drawer
    private boolean fxOpen = false;
    private int fxMask = 0;
    private final RectF rectPanel = new RectF();
    private final RectF rectPanelClose = new RectF();
    private final RectF rectPanelReset = new RectF();
    private final RectF rectPanelPtt = new RectF();

    private final FxItem[] fxItems = new FxItem[] {
        new FxItem("Head 180",    KordBridge.FX_HEAD_180),
        new FxItem("Head Flip",   KordBridge.FX_HEAD_UPSIDE),
        new FxItem("Exorcist",    KordBridge.FX_HEAD_SPIN),
        new FxItem("Neck Tilt",   KordBridge.FX_NECK_BREAK),
        new FxItem("Bobblehead",  KordBridge.FX_BOBBLEHEAD),
        new FxItem("Twisted",     KordBridge.FX_TWISTED_ARMS),
        new FxItem("Helicopter",  KordBridge.FX_HELICOPTER),
        new FxItem("T-Pose",      KordBridge.FX_TPOSE),
        new FxItem("Naruto Run",  KordBridge.FX_NARUTO_RUN),
        new FxItem("Wave",        KordBridge.FX_WAVE),
        new FxItem("Clap",        KordBridge.FX_CLAP),
        new FxItem("Flail",       KordBridge.FX_FLAIL),
        new FxItem("Dance",       KordBridge.FX_DANCE),
        new FxItem("Spin",        KordBridge.FX_SPIN_BODY),
        new FxItem("Glitch",      KordBridge.FX_GLITCH),
        new FxItem("Selfie Cam",  KordBridge.FX_SELFIE_CAM),
        new FxItem("3rd Person",  KordBridge.FX_THIRD_PERSON),
        new FxItem("Invert Cam",  KordBridge.FX_INVERT_CAM),
    };

    public KordHudView(Context context) {
        super(context);
        dp = context.getResources().getDisplayMetrics().density;

        pBg.setStyle(Paint.Style.FILL);
        pBg.setColor(0x8810151E);

        pBgDim.setStyle(Paint.Style.FILL);
        pBgDim.setColor(0x5210151E);

        pStroke.setStyle(Paint.Style.STROKE);
        pStroke.setStrokeWidth(1.6f * dp);
        pStroke.setColor(0x88E2E8F0);

        pStrokeSubtle.setStyle(Paint.Style.STROKE);
        pStrokeSubtle.setStrokeWidth(1.2f * dp);
        pStrokeSubtle.setColor(0x40FFFFFF);

        pActive.setStyle(Paint.Style.FILL);
        pActive.setColor(0xCC22C55E);

        pMicLive.setStyle(Paint.Style.FILL);
        pMicLive.setColor(0xD616A34A);

        pMicLiveRing.setStyle(Paint.Style.STROKE);
        pMicLiveRing.setStrokeWidth(2.2f * dp);
        pMicLiveRing.setColor(0xEE86EFAC);

        pMicMutedBg.setStyle(Paint.Style.FILL);
        pMicMutedBg.setColor(0x9018131C);

        pMicMutedRing.setStyle(Paint.Style.STROKE);
        pMicMutedRing.setStrokeWidth(1.8f * dp);
        pMicMutedRing.setColor(0xCCF87171);

        pMicIcon.setStyle(Paint.Style.STROKE);
        pMicIcon.setStrokeWidth(1.8f * dp);
        pMicIcon.setStrokeCap(Paint.Cap.ROUND);
        pMicIcon.setColor(0xFFFFFFFF);

        pMicSlash.setStyle(Paint.Style.STROKE);
        pMicSlash.setStrokeWidth(2.0f * dp);
        pMicSlash.setStrokeCap(Paint.Cap.ROUND);
        pMicSlash.setColor(0xFFFCA5A5);

        pKnob.setStyle(Paint.Style.FILL);
        pKnob.setColor(0xCCFFFFFF);

        pText.setColor(0xFFFFFFFF);
        pText.setTextAlign(Paint.Align.CENTER);
        pText.setTextSize(12.0f * dp);
        pText.setFakeBoldText(true);

        pSmallText.setColor(0xFFFFFFFF);
        pSmallText.setTextAlign(Paint.Align.CENTER);
        pSmallText.setTextSize(10.8f * dp);
        pSmallText.setFakeBoldText(true);

        pTinyText.setColor(0xF0FFFFFF);
        pTinyText.setTextAlign(Paint.Align.CENTER);
        pTinyText.setTextSize(9.5f * dp);
        pTinyText.setFakeBoldText(true);

        pTitleText.setColor(0xFFF1F5F9);
        pTitleText.setTextAlign(Paint.Align.LEFT);
        pTitleText.setTextSize(13.0f * dp);
        pTitleText.setFakeBoldText(true);

        pCross.setStyle(Paint.Style.FILL);
        pCross.setColor(0xDDFFFFFF);

        pCrossOut.setStyle(Paint.Style.STROKE);
        pCrossOut.setStrokeWidth(1.4f * dp);
        pCrossOut.setColor(0x99000000);

        pPanelBg.setStyle(Paint.Style.FILL);
        pPanelBg.setColor(0xD60F141E);

        pFxOn.setStyle(Paint.Style.FILL);
        pFxOn.setColor(0xCC7C3AED);

        pFxOff.setStyle(Paint.Style.FILL);
        pFxOff.setColor(0xAA1E2534);

        pResetBg.setStyle(Paint.Style.FILL);
        pResetBg.setColor(0xCCB91C1C);

        pRejoinBg.setStyle(Paint.Style.FILL);
        pRejoinBg.setColor(0x9E1E6B8A);

        pPttOnBg.setStyle(Paint.Style.FILL);
        pPttOnBg.setColor(0xCC0F766E);

        setClickable(true);
        setFocusable(false);

        syncMicState();
    }

    private boolean isMicMuted() {
        return pttMode ? !pttHeld : openMicMuted;
    }

    private void syncMicState() {
        KordBridge.setMicMuted(isMicMuted());
    }

    private void syncButtons() {
        int mask = 0;
        for (CircleBtn b : actionBtns) {
            if (b.active) mask |= b.bit;
        }
        KordBridge.setButtons(mask);
    }

    public void releaseTransientInputs() {
        joyPointerId = -1;
        joyCurBaseX = joyBaseX;
        joyCurBaseY = joyBaseY;
        joyKnobX = joyBaseX;
        joyKnobY = joyBaseY;
        lookPointerId = -1;
        micPointerId = -1;
        pttHeld = false;
        for (CircleBtn b : actionBtns) {
            if (!b.toggle) {
                b.pointerId = -1;
                b.active = false;
            }
        }
        KordBridge.setMove(0f, 0f);
        syncButtons();
        syncMicState();
        postInvalidate();
    }

    @Override
    protected void onSizeChanged(int w, int h, int oldw, int oldh) {
        super.onSizeChanged(w, h, oldw, oldh);
        float margin = 20f * dp;

        joyRadius = Math.min(h * 0.19f, 72f * dp);
        joyKnobRadius = joyRadius * 0.42f;
        joyBaseX = margin + joyRadius + 16f * dp;
        joyBaseY = h - margin - joyRadius - 8f * dp;
        if (joyPointerId == -1) {
            joyCurBaseX = joyBaseX;
            joyCurBaseY = joyBaseY;
            joyKnobX = joyBaseX;
            joyKnobY = joyBaseY;
        }

        float rBig = 35f * dp;
        float rMed = 30f * dp;
        float rSmall = 24f * dp;

        btnJump.r  = rBig;
        btnJump.cx = w - margin - rBig - 6f * dp;
        btnJump.cy = h - margin - rBig - 6f * dp;

        btnRGrab.r  = rMed;
        btnRGrab.cx = btnJump.cx - rBig - rMed - 15f * dp;
        btnRGrab.cy = h - margin - rMed - 10f * dp;

        btnLGrab.r  = rMed;
        btnLGrab.cx = btnRGrab.cx - 8f * dp;
        btnLGrab.cy = btnRGrab.cy - rMed * 2f - 14f * dp;

        btnRun.r  = rSmall;
        btnRun.cx = btnJump.cx + 4f * dp;
        btnRun.cy = btnJump.cy - rBig - rSmall - 14f * dp;

        // Dedicated Push-to-Talk button cleanly above RUN, below MENU
        micR  = 28f * dp;
        micCx = btnRun.cx;
        micCy = btnRun.cy - rSmall - micR - 14f * dp;

        btnMenu.r  = 23f * dp;
        btnMenu.cx = w - margin - btnMenu.r;
        btnMenu.cy = margin + btnMenu.r;

        // Top-left utility pills: [HUD] [SENS 2] [FX] [REJOIN]
        float pillH = 28f * dp;
        float gap = 8f * dp;
        rectHudToggle.set(margin, margin, margin + 52f * dp, margin + pillH);
        rectSens.set(rectHudToggle.right + gap, margin, rectHudToggle.right + gap + 64f * dp, margin + pillH);
        rectFx.set(rectSens.right + gap, margin, rectSens.right + gap + 48f * dp, margin + pillH);
        rectRejoin.set(rectFx.right + gap, margin, rectFx.right + gap + 64f * dp, margin + pillH);

        // Emotes & Camera 3-column drawer
        float panelW = Math.min(w * 0.56f, 404f * dp);
        float panelH = Math.min(h - margin * 2f - pillH - 12f * dp, 296f * dp);
        float pLeft = margin;
        float pTop = margin + pillH + 10f * dp;
        rectPanel.set(pLeft, pTop, pLeft + panelW, pTop + panelH);

        float pad = 10f * dp;
        float hdrH = 26f * dp;
        float hdrTop = rectPanel.top + 8f * dp;
        rectPanelClose.set(rectPanel.right - pad - 28f * dp, hdrTop,
                           rectPanel.right - pad, hdrTop + hdrH);
        rectPanelReset.set(rectPanelClose.left - 6f * dp - 54f * dp, hdrTop,
                           rectPanelClose.left - 6f * dp, hdrTop + hdrH);
        rectPanelPtt.set(rectPanelReset.left - 6f * dp - 58f * dp, hdrTop,
                         rectPanelReset.left - 6f * dp, hdrTop + hdrH);

        int cols = 3;
        int rows = (fxItems.length + cols - 1) / cols;
        float gridTop = hdrTop + hdrH + 10f * dp;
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

    private boolean hitMic(float x, float y) {
        float dx = x - micCx;
        float dy = y - micCy;
        return (dx * dx + dy * dy) <= (micR * 1.18f) * (micR * 1.18f);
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

    private void doRejoin() {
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
                    if (!hudVisible) fxOpen = false;
                    invalidate();
                    return true;
                }
                if (hudVisible && rectSens.contains(x, y)) {
                    sensLevel = (sensLevel + 1) % SENS_VALUES.length;
                    invalidate();
                    return true;
                }
                if (hudVisible && rectFx.contains(x, y)) {
                    fxOpen = !fxOpen;
                    invalidate();
                    return true;
                }
                if (hudVisible && rectRejoin.contains(x, y)) {
                    doRejoin();
                    return true;
                }

                if (hudVisible && fxOpen && rectPanel.contains(x, y)) {
                    if (rectPanelClose.contains(x, y)) {
                        fxOpen = false;
                        invalidate();
                        return true;
                    }
                    if (rectPanelReset.contains(x, y)) {
                        fxMask = 0;
                        KordBridge.setFxMask(0);
                        invalidate();
                        return true;
                    }
                    if (rectPanelPtt.contains(x, y)) {
                        pttMode = !pttMode;
                        pttHeld = false;
                        micPointerId = -1;
                        if (!pttMode) openMicMuted = false;
                        syncMicState();
                        invalidate();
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

                if (hudVisible && hitMic(x, y)) {
                    if (pttMode) {
                        micPointerId = pid;
                        pttHeld = true;
                    } else {
                        openMicMuted = !openMicMuted;
                    }
                    syncMicState();
                    invalidate();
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
                        && !(fxOpen && rectPanel.contains(x, y))) {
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
                if (pttMode && (cancelAll || pid == micPointerId)) {
                    micPointerId = -1;
                    pttHeld = false;
                    syncMicState();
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

    private void drawMicButton(Canvas c) {
        boolean muted = isMicMuted();
        c.drawCircle(micCx, micCy, micR, muted ? pMicMutedBg : pMicLive);
        c.drawCircle(micCx, micCy, micR, muted ? pMicMutedRing : pMicLiveRing);

        // Vector microphone icon in upper half of the button
        float icx = micCx;
        float icy = micCy - 5.5f * dp;
        float capW = 3.6f * dp;
        float capH = 6.2f * dp;

        micRect.set(icx - capW, icy - capH, icx + capW, icy + capH * 0.65f);
        pMicIcon.setStyle(Paint.Style.FILL);
        c.drawRoundRect(micRect, capW, capW, pMicIcon);

        // Mic cradle arc + stem
        pMicIcon.setStyle(Paint.Style.STROKE);
        float arcR = 6.6f * dp;
        micRect.set(icx - arcR, icy - 1.5f * dp, icx + arcR, icy + arcR + 1.5f * dp);
        c.drawArc(micRect, 15f, 150f, false, pMicIcon);
        float stemTop = icy + arcR + 1.5f * dp;
        float stemBot = stemTop + 3.2f * dp;
        c.drawLine(icx, stemTop, icx, stemBot, pMicIcon);
        c.drawLine(icx - 4.0f * dp, stemBot, icx + 4.0f * dp, stemBot, pMicIcon);

        if (muted) {
            c.drawLine(icx - 7.5f * dp, icy - 6.5f * dp, icx + 7.5f * dp, icy + 8.0f * dp, pMicSlash);
        }

        String label;
        if (pttMode) {
            label = muted ? "TALK" : "LIVE";
        } else {
            label = muted ? "MUTED" : "MIC";
        }
        c.drawText(label, micCx, micCy + micR * 0.64f, pTinyText);
    }

    @Override
    protected void onDraw(Canvas canvas) {
        super.onDraw(canvas);

        drawPill(canvas, rectHudToggle, hudVisible ? "HUD" : "SHOW",
                hudVisible ? pBg : pBgDim, pSmallText);
        if (!hudVisible) return;

        drawPill(canvas, rectSens, SENS_LABELS[sensLevel], pBg, pSmallText);
        drawPill(canvas, rectFx, fxMask != 0 ? "FX •" : "FX",
                (fxOpen || fxMask != 0) ? pFxOn : pBg, pSmallText);
        drawPill(canvas, rectRejoin, "REJOIN", pRejoinBg, pSmallText);

        // Center crosshair dot
        float cx = getWidth() * 0.5f;
        float cy = getHeight() * 0.5f;
        canvas.drawCircle(cx, cy, 3.0f * dp, pCrossOut);
        canvas.drawCircle(cx, cy, 2.3f * dp, pCross);

        // Left floating joystick
        if (!fxOpen) {
            canvas.drawCircle(joyCurBaseX, joyCurBaseY, joyRadius, pBg);
            canvas.drawCircle(joyCurBaseX, joyCurBaseY, joyRadius * 0.52f, pStrokeSubtle);
            canvas.drawCircle(joyCurBaseX, joyCurBaseY, joyRadius, pStroke);
            canvas.drawCircle(joyKnobX, joyKnobY, joyKnobRadius, pKnob);
        }

        // Action buttons + Push-to-Talk mic button
        for (CircleBtn b : actionBtns) {
            canvas.drawCircle(b.cx, b.cy, b.r, b.active ? pActive : pBg);
            canvas.drawCircle(b.cx, b.cy, b.r, pStroke);
            float ty = b.cy - (pText.descent() + pText.ascent()) * 0.5f;
            canvas.drawText(b.label, b.cx, ty, pText);
        }
        drawMicButton(canvas);

        // Emotes & Camera drawer
        if (fxOpen) {
            canvas.drawRoundRect(rectPanel, 14f * dp, 14f * dp, pPanelBg);
            canvas.drawRoundRect(rectPanel, 14f * dp, 14f * dp, pStroke);

            float titleY = rectPanel.top + 25f * dp;
            canvas.drawText("Emotes & Camera", rectPanel.left + 12f * dp, titleY, pTitleText);
            drawPill(canvas, rectPanelPtt, pttMode ? "PTT" : "OPEN",
                    pttMode ? pPttOnBg : pFxOff, pSmallText);
            drawPill(canvas, rectPanelReset, "Reset", pResetBg, pSmallText);
            drawPill(canvas, rectPanelClose, "×", pBg, pText);

            for (FxItem item : fxItems) {
                boolean on = (fxMask & item.bit) != 0;
                drawPill(canvas, item.rect, item.label, on ? pFxOn : pFxOff, pSmallText);
            }
        }
    }
}
