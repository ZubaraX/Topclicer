package com.zubarax.autoclick

import android.accessibilityservice.AccessibilityService
import android.accessibilityservice.GestureDescription
import android.content.Context
import android.graphics.Path
import android.graphics.PixelFormat
import android.os.Handler
import android.os.Looper
import android.view.Gravity
import android.view.LayoutInflater
import android.view.MotionEvent
import android.view.View
import android.view.WindowManager
import android.view.accessibility.AccessibilityEvent
import android.widget.TextView
import android.widget.Toast
import kotlin.math.abs
import kotlin.random.Random

/**
 * Does the actual tapping through [dispatchGesture], and owns the two overlay
 * windows (the floating panel and the point picker). Accessibility overlays do
 * not need the "draw over other apps" permission.
 */
class ClickService : AccessibilityService() {

    companion object {
        @Volatile
        var instance: ClickService? = null

        /** the UI subscribes to this to refresh itself */
        var onStateChanged: (() -> Unit)? = null

        val isConnected: Boolean get() = instance != null
        val isRunning: Boolean get() = instance?.running == true
        val tapCount: Int get() = instance?.taps ?: 0
    }

    private lateinit var settings: Settings
    private lateinit var wm: WindowManager
    private val handler = Handler(Looper.getMainLooper())

    private var running = false
    private var taps = 0
    private var cycles = 0
    private var index = 0

    private var panel: View? = null
    private var panelParams: WindowManager.LayoutParams? = null
    private var picker: View? = null

    // ---------------------------------------------------------------- lifecycle

    override fun onServiceConnected() {
        super.onServiceConnected()
        instance = this
        settings = Settings(this)
        wm = getSystemService(Context.WINDOW_SERVICE) as WindowManager
        if (settings.panelVisible) showPanel()
        notifyState()
    }

    override fun onDestroy() {
        stopClicking()
        hidePanel()
        hidePicker()
        instance = null
        notifyState()
        super.onDestroy()
    }

    override fun onAccessibilityEvent(event: AccessibilityEvent?) = Unit
    override fun onInterrupt() = Unit

    private fun notifyState() = handler.post { onStateChanged?.invoke() }

    // ---------------------------------------------------------------- clicking

    fun startClicking(countdownSeconds: Int = 0) {
        if (running) return
        if (settings.points.isEmpty()) {
            toast(getString(R.string.no_points))
            return
        }
        taps = 0
        cycles = 0
        index = 0

        if (countdownSeconds > 0) {
            running = true
            notifyState()
            countdown(countdownSeconds)
        } else {
            running = true
            notifyState()
            updatePanel()
            handler.post(tick)
        }
    }

    private fun countdown(left: Int) {
        if (!running) return
        if (left <= 0) {
            updatePanel()
            handler.post(tick)
            return
        }
        setPanelText("$left", "▶")
        handler.postDelayed({ countdown(left - 1) }, 1000)
    }

    fun stopClicking() {
        if (!running) return
        running = false
        handler.removeCallbacks(tick)
        updatePanel()
        notifyState()
    }

    fun toggle() = if (running) stopClicking() else startClicking()

    private val tick = object : Runnable {
        override fun run() {
            if (!running) return

            val points = settings.points
            if (points.isEmpty()) {
                stopClicking()
                return
            }

            val point = points[index % points.size]
            tapAt(point.x.toFloat(), point.y.toFloat())

            taps++
            index++
            if (index % points.size == 0) cycles++
            updatePanel()

            if (!settings.infinite) {
                val done = if (points.size > 1) cycles else taps
                if (done >= settings.repeats) {
                    stopClicking()
                    return
                }
            }
            handler.postDelayed(this, nextDelay())
        }
    }

    private fun nextDelay(): Long {
        var delay = settings.intervalMs
        val jitter = settings.jitter
        if (jitter > 0) delay += Random.nextInt(-jitter, jitter + 1)
        val floor = settings.tapMs + 20
        return delay.coerceAtLeast(floor).toLong()
    }

    private fun tapAt(x: Float, y: Float) {
        val duration = settings.tapMs.toLong().coerceAtLeast(1L)
        dispatchTap(x, y, duration)
        if (settings.doubleTap) {
            handler.postDelayed({ dispatchTap(x, y, duration) }, duration + 40)
        }
    }

    private fun dispatchTap(x: Float, y: Float, duration: Long) {
        val path = Path().apply { moveTo(x, y) }
        val gesture = GestureDescription.Builder()
            .addStroke(GestureDescription.StrokeDescription(path, 0, duration))
            .build()
        dispatchGesture(gesture, null, null)
    }

    // ---------------------------------------------------------------- panel

    fun setPanelVisible(visible: Boolean) {
        settings.panelVisible = visible
        if (visible) showPanel() else hidePanel()
    }

    private fun showPanel() {
        if (panel != null) return

        val view = LayoutInflater.from(this).inflate(R.layout.overlay_panel, null)
        val params = WindowManager.LayoutParams(
            WindowManager.LayoutParams.WRAP_CONTENT,
            WindowManager.LayoutParams.WRAP_CONTENT,
            WindowManager.LayoutParams.TYPE_ACCESSIBILITY_OVERLAY,
            WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE or
                WindowManager.LayoutParams.FLAG_NOT_TOUCH_MODAL,
            PixelFormat.TRANSLUCENT,
        ).apply {
            gravity = Gravity.TOP or Gravity.START
            x = settings.panelX
            y = settings.panelY
        }

        var downX = 0f
        var downY = 0f
        var startX = 0
        var startY = 0
        var dragged = false

        view.setOnTouchListener { v, event ->
            when (event.actionMasked) {
                MotionEvent.ACTION_DOWN -> {
                    downX = event.rawX
                    downY = event.rawY
                    startX = params.x
                    startY = params.y
                    dragged = false
                    true
                }
                MotionEvent.ACTION_MOVE -> {
                    val dx = event.rawX - downX
                    val dy = event.rawY - downY
                    if (abs(dx) > 12 || abs(dy) > 12) dragged = true
                    if (dragged) {
                        params.x = startX + dx.toInt()
                        params.y = startY + dy.toInt()
                        wm.updateViewLayout(v, params)
                    }
                    true
                }
                MotionEvent.ACTION_UP -> {
                    if (dragged) {
                        settings.panelX = params.x
                        settings.panelY = params.y
                    } else {
                        v.performClick()
                        toggle()
                    }
                    true
                }
                else -> false
            }
        }

        wm.addView(view, params)
        panel = view
        panelParams = params
        updatePanel()
    }

    private fun hidePanel() {
        panel?.let { runCatching { wm.removeView(it) } }
        panel = null
        panelParams = null
    }

    private fun updatePanel() {
        val label = if (running) taps.toString() else settings.points.size.toString()
        setPanelText(label, if (running) "■" else "▶")
    }

    private fun setPanelText(text: String, icon: String) {
        val view = panel ?: return
        view.findViewById<TextView>(R.id.panel_icon).apply {
            this.text = icon
            setTextColor(
                if (running) resources.getColor(R.color.stop, null)
                else resources.getColor(R.color.accent, null)
            )
        }
        view.findViewById<TextView>(R.id.panel_count).text = text
    }

    // ---------------------------------------------------------------- picker

    fun startPicking() {
        if (picker != null) return
        stopClicking()

        val root = LayoutInflater.from(this).inflate(R.layout.overlay_picker, null)
        val canvas = root.findViewById<PickerView>(R.id.canvas)
        val hint = root.findViewById<TextView>(R.id.hint)

        canvas.points.addAll(settings.points)
        fun refreshHint() {
            hint.text = if (canvas.points.isEmpty()) getString(R.string.pick_hint)
            else getString(R.string.pick_count, canvas.points.size)
        }
        canvas.onChanged = { refreshHint() }
        refreshHint()

        root.findViewById<View>(R.id.btn_undo).setOnClickListener { canvas.undo() }
        root.findViewById<View>(R.id.btn_clear).setOnClickListener { canvas.clear() }
        root.findViewById<View>(R.id.btn_done).setOnClickListener {
            settings.points = canvas.points.toList()
            hidePicker()
            updatePanel()
            notifyState()
            toast(getString(R.string.points_saved, canvas.points.size))
        }

        val params = WindowManager.LayoutParams(
            WindowManager.LayoutParams.MATCH_PARENT,
            WindowManager.LayoutParams.MATCH_PARENT,
            WindowManager.LayoutParams.TYPE_ACCESSIBILITY_OVERLAY,
            WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE or
                WindowManager.LayoutParams.FLAG_LAYOUT_IN_SCREEN or
                WindowManager.LayoutParams.FLAG_LAYOUT_NO_LIMITS,
            PixelFormat.TRANSLUCENT,
        )

        wm.addView(root, params)
        picker = root
    }

    private fun hidePicker() {
        picker?.let { runCatching { wm.removeView(it) } }
        picker = null
    }

    private fun toast(text: String) =
        Toast.makeText(this, text, Toast.LENGTH_SHORT).show()
}
