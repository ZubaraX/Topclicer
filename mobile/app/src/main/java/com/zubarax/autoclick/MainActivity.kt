package com.zubarax.autoclick

import android.content.Intent
import android.os.Bundle
import android.widget.EditText
import android.widget.Toast
import androidx.appcompat.app.AppCompatActivity
import com.zubarax.autoclick.databinding.ActivityMainBinding
import android.provider.Settings as SysSettings

class MainActivity : AppCompatActivity() {

    private lateinit var ui: ActivityMainBinding
    private lateinit var settings: Settings

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        ui = ActivityMainBinding.inflate(layoutInflater)
        setContentView(ui.root)
        settings = Settings(this)

        ui.btnEnable.setOnClickListener { openAccessibilitySettings() }

        ui.toggleKind.addOnButtonCheckedListener { _, id, checked ->
            if (checked) settings.doubleTap = (id == R.id.btnDouble)
        }

        ui.toggleRepeats.addOnButtonCheckedListener { _, id, checked ->
            if (checked) {
                settings.infinite = (id == R.id.btnAlways)
                ui.etRepeats.isEnabled = !settings.infinite
                ui.etRepeats.alpha = if (settings.infinite) 0.45f else 1f
            }
        }

        ui.btnPick.setOnClickListener { pickPoints() }

        ui.btnClearPoints.setOnClickListener {
            settings.points = emptyList()
            refresh()
        }

        ui.swFloating.setOnCheckedChangeListener { _, on ->
            settings.panelVisible = on
            ClickService.instance?.setPanelVisible(on)
        }

        ui.btnStart.setOnClickListener { startOrStop() }

        ClickService.onStateChanged = { runOnUiThread { refresh() } }
        loadFields()
    }

    override fun onResume() {
        super.onResume()
        refresh()
    }

    override fun onPause() {
        saveFields()
        super.onPause()
    }

    override fun onDestroy() {
        ClickService.onStateChanged = null
        super.onDestroy()
    }

    // ------------------------------------------------------------------ state

    private fun loadFields() {
        ui.etHours.setText(settings.hours.toString())
        ui.etMins.setText(settings.mins.toString())
        ui.etSecs.setText(settings.secs.toString())
        ui.etMs.setText(settings.ms.toString())
        ui.etJitter.setText(settings.jitter.toString())
        ui.etTapLen.setText(settings.tapMs.toString())
        ui.etRepeats.setText(settings.repeats.toString())

        ui.toggleKind.check(if (settings.doubleTap) R.id.btnDouble else R.id.btnSingle)
        ui.toggleRepeats.check(if (settings.infinite) R.id.btnAlways else R.id.btnCounter)
        ui.swFloating.isChecked = settings.panelVisible
    }

    private fun saveFields() {
        settings.hours = ui.etHours.intValue(0, 0, 99)
        settings.mins = ui.etMins.intValue(0, 0, 59)
        settings.secs = ui.etSecs.intValue(0, 0, 59)
        settings.ms = ui.etMs.intValue(200, 0, 999)
        settings.jitter = ui.etJitter.intValue(0, 0, 5000)
        settings.tapMs = ui.etTapLen.intValue(40, 1, 5000)
        settings.repeats = ui.etRepeats.intValue(50, 1, 999_999)
    }

    private fun refresh() {
        val connected = ClickService.isConnected
        val running = ClickService.isRunning

        ui.statusTitle.setText(if (connected) R.string.service_on_title else R.string.service_off_title)
        ui.statusBody.setText(if (connected) R.string.service_on_body else R.string.service_off_body)
        ui.btnEnable.visibility = if (connected) android.view.View.GONE else android.view.View.VISIBLE

        val count = settings.points.size
        ui.tvPoints.text =
            if (count == 0) getString(R.string.points_none) else getString(R.string.points_set, count)

        ui.btnStart.setText(if (running) R.string.stop else R.string.start)
        ui.btnStart.setBackgroundResource(if (running) R.drawable.bg_stop else R.drawable.bg_primary)

        ui.etRepeats.isEnabled = !settings.infinite
        ui.etRepeats.alpha = if (settings.infinite) 0.45f else 1f
    }

    // ------------------------------------------------------------------ actions

    private fun pickPoints() {
        val service = ClickService.instance
        if (service == null) {
            toast(getString(R.string.need_service))
            openAccessibilitySettings()
            return
        }
        saveFields()
        service.startPicking()
        moveTaskToBack(true)
    }

    private fun startOrStop() {
        val service = ClickService.instance
        if (service == null) {
            toast(getString(R.string.need_service))
            openAccessibilitySettings()
            return
        }
        saveFields()

        if (ClickService.isRunning) {
            service.stopClicking()
        } else {
            if (settings.points.isEmpty()) {
                toast(getString(R.string.no_points))
                return
            }
            service.startClicking(countdownSeconds = 3)
            moveTaskToBack(true)
        }
        refresh()
    }

    private fun openAccessibilitySettings() =
        startActivity(Intent(SysSettings.ACTION_ACCESSIBILITY_SETTINGS))

    private fun toast(text: String) = Toast.makeText(this, text, Toast.LENGTH_SHORT).show()

    private fun EditText.intValue(def: Int, min: Int, max: Int): Int =
        (text.toString().trim().toIntOrNull() ?: def).coerceIn(min, max)
}
