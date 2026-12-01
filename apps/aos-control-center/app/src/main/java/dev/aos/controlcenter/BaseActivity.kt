package dev.aos.controlcenter

import android.app.Activity
import android.content.Intent
import android.graphics.Typeface
import android.os.Bundle
import android.view.Gravity
import android.view.View
import android.widget.Button
import android.widget.LinearLayout
import android.widget.TextView
import dev.aos.controlcenter.core.Device

/**
 * Shared shell for every Control Center screen: header, tab bar and a vertical
 * content list. Content is built programmatically to keep resource processing
 * (and therefore build RAM) small.
 */
abstract class BaseActivity : Activity() {

    protected abstract val titleRes: Int

    protected lateinit var content: LinearLayout
        private set

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        setContentView(R.layout.base_screen)
        content = findViewById(R.id.content)
        findViewById<TextView>(R.id.screen_title).setText(titleRes)
        findViewById<TextView>(R.id.screen_subtitle).text = subtitle()
        findViewById<Button>(R.id.btn_refresh).setOnClickListener { refresh() }
        bindTabs()
    }

    protected open fun subtitle(): String = Device.summary()

    override fun onResume() {
        super.onResume()
        refresh()
    }

    protected fun refresh() {
        if (!::content.isInitialized) return
        content.removeAllViews()
        try {
            populate()
        } catch (t: Throwable) {
            section("Hata")
            row("Ekran yüklenemedi", t.javaClass.simpleName + ": " + (t.message ?: "bilinmeyen"))
        }
    }

    protected abstract fun populate()

    private fun bindTabs() {
        val tabs: List<Pair<Int, Class<out Activity>>> = listOf(
            R.id.tab_dashboard to MainActivity::class.java,
            R.id.tab_cpu to CpuActivity::class.java,
            R.id.tab_memory to MemoryActivity::class.java,
            R.id.tab_power to PowerActivity::class.java,
            R.id.tab_about to AboutActivity::class.java
        )
        for ((id, cls) in tabs) {
            val button = findViewById<Button>(id)
            if (cls == javaClass) {
                button.isEnabled = false
                button.alpha = 0.45f
            } else {
                button.setOnClickListener { startActivity(Intent(this, cls)) }
            }
        }
    }

    // ---------------------------------------------------------------- UI helpers

    private fun dp(value: Int): Int = (value * resources.displayMetrics.density).toInt()

    protected fun section(title: String) {
        val view = TextView(this)
        view.text = title.uppercase()
        view.setTextSize(12f)
        view.setTypeface(Typeface.DEFAULT_BOLD)
        view.setTextColor(0xFF7F8C99.toInt())
        view.letterSpacing = 0.08f
        val lp = LinearLayout.LayoutParams(
            LinearLayout.LayoutParams.MATCH_PARENT,
            LinearLayout.LayoutParams.WRAP_CONTENT
        )
        lp.topMargin = dp(20)
        lp.bottomMargin = dp(4)
        content.addView(view, lp)
    }

    protected fun row(label: String, value: String, mono: Boolean = false) {
        val rowView = LinearLayout(this)
        rowView.orientation = LinearLayout.HORIZONTAL
        rowView.gravity = Gravity.CENTER_VERTICAL
        rowView.setPadding(0, dp(10), 0, dp(10))

        val labelView = TextView(this)
        labelView.text = label
        labelView.setTextSize(13f)
        labelView.setTextColor(0xFF93A1AE.toInt())
        rowView.addView(
            labelView,
            LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 0.42f)
        )

        val valueView = TextView(this)
        valueView.text = value
        valueView.setTextSize(13f)
        valueView.setTextColor(0xFFE8EDF2.toInt())
        valueView.gravity = Gravity.END
        valueView.setTextIsSelectable(true)
        if (mono) valueView.setTypeface(Typeface.MONOSPACE)
        rowView.addView(
            valueView,
            LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 0.58f)
        )

        content.addView(
            rowView,
            LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT,
                LinearLayout.LayoutParams.WRAP_CONTENT
            )
        )
        divider()
    }

    protected fun note(text: String) {
        val view = TextView(this)
        view.text = text
        view.setTextSize(12f)
        view.setTextColor(0xFF93A1AE.toInt())
        view.setLineSpacing(dp(3).toFloat(), 1f)
        val lp = LinearLayout.LayoutParams(
            LinearLayout.LayoutParams.MATCH_PARENT,
            LinearLayout.LayoutParams.WRAP_CONTENT
        )
        lp.topMargin = dp(8)
        content.addView(view, lp)
    }

    /**
     * Row of equally weighted action buttons, e.g. power profiles or metric
     * toggles. Kept small so four buttons fit on a phone width.
     */
    protected fun actionsRow(vararg actions: Pair<String, () -> Unit>) {
        val rowView = LinearLayout(this)
        rowView.orientation = LinearLayout.HORIZONTAL
        rowView.setPadding(0, dp(4), 0, dp(8))
        for ((text, action) in actions) {
            val button = Button(this)
            button.text = text
            button.textSize = 12f
            button.isAllCaps = false
            button.minWidth = 0
            button.minimumWidth = 0
            button.setPadding(dp(2), 0, dp(2), 0)
            button.setTextColor(0xFF3DDC84.toInt())
            button.setOnClickListener { action() }
            rowView.addView(
                button,
                LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f)
            )
        }
        content.addView(
            rowView,
            LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT,
                LinearLayout.LayoutParams.WRAP_CONTENT
            )
        )
    }

    private fun divider() {
        val view = View(this)
        view.setBackgroundColor(0xFF1E2830.toInt())
        content.addView(
            view,
            LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, dp(1))
        )
    }
}
