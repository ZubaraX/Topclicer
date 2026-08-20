package com.zubarax.autoclick

import android.content.Context
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.Paint
import android.util.AttributeSet
import android.view.MotionEvent
import android.view.View

/** Full-screen overlay: every tap becomes a numbered point. */
class PickerView @JvmOverloads constructor(
    context: Context,
    attrs: AttributeSet? = null,
) : View(context, attrs) {

    val points = mutableListOf<TapPoint>()
    var onChanged: (() -> Unit)? = null

    private val loc = IntArray(2)
    private val density = resources.displayMetrics.density

    private val dim = Paint().apply { color = Color.argb(90, 6, 8, 12) }
    private val fill = Paint(Paint.ANTI_ALIAS_FLAG).apply { color = Color.parseColor("#4F7CFF") }
    private val ring = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        style = Paint.Style.STROKE
        strokeWidth = 2f * density
        color = Color.parseColor("#CCFFFFFF")
    }
    private val link = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        style = Paint.Style.STROKE
        strokeWidth = 1.5f * density
        color = Color.parseColor("#668B5CF6")
    }
    private val label = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        color = Color.WHITE
        textAlign = Paint.Align.CENTER
        textSize = 13f * density
        isFakeBoldText = true
    }

    fun clear() {
        points.clear()
        invalidate()
        onChanged?.invoke()
    }

    fun undo() {
        if (points.isNotEmpty()) {
            points.removeAt(points.size - 1)
            invalidate()
            onChanged?.invoke()
        }
    }

    override fun onTouchEvent(event: MotionEvent): Boolean {
        if (event.actionMasked == MotionEvent.ACTION_DOWN) {
            points.add(TapPoint(event.rawX.toInt(), event.rawY.toInt()))
            invalidate()
            onChanged?.invoke()
        }
        return true
    }

    override fun onDraw(canvas: Canvas) {
        super.onDraw(canvas)
        canvas.drawRect(0f, 0f, width.toFloat(), height.toFloat(), dim)

        getLocationOnScreen(loc)
        val r = 17f * density

        var prevX = 0f
        var prevY = 0f
        points.forEachIndexed { i, p ->
            val cx = (p.x - loc[0]).toFloat()
            val cy = (p.y - loc[1]).toFloat()

            if (i > 0) canvas.drawLine(prevX, prevY, cx, cy, link)
            canvas.drawCircle(cx, cy, r, fill)
            canvas.drawCircle(cx, cy, r, ring)
            canvas.drawText("${i + 1}", cx, cy + 5f * density, label)

            prevX = cx
            prevY = cy
        }
    }
}
