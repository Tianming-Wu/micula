package dev.micula.demo

import android.accessibilityservice.AccessibilityServiceInfo
import android.app.Activity
import android.app.Instrumentation
import android.content.Intent
import android.os.Bundle
import android.view.KeyEvent
import android.os.SystemClock
import android.view.accessibility.AccessibilityNodeInfo
import dev.micula.*

class SemanticsInstrumentation : Instrumentation() {
    override fun onCreate(arguments: Bundle?) { super.onCreate(arguments); start() }
    override fun onStart() {
        val result=Bundle()
        var activity: Activity?=null
        var view: MiculaView?=null
        try {
            val service=uiAutomation
            service.serviceInfo=service.serviceInfo.apply {
                flags=flags or AccessibilityServiceInfo.FLAG_REPORT_VIEW_IDS
            }
            activity=startActivitySync(Intent(targetContext,MainActivity::class.java).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK))
            var changes=0
            var commits=0
            lateinit var toggle: MiculaToggle
            lateinit var slider: MiculaValue
            runOnMainSync {
                view=MiculaView(activity)
                activity.setContentView(view)
                view!!.setContent {
                    toggle=toggle("Power") { changes++ }.apply {
                        automationId="power"
                        accessibleName="电源"
                        accessibleDescription="设备电源"
                    }
                    slider=slider(.2f,onCommit={commits++}).apply { automationId="volume" }
                    textField(hint="Input")
                    repeat(60) { label("Line $it").automationId="line_$it" }
                }
            }
            fun nodes(): List<AccessibilityNodeInfo> {
                val all=mutableListOf<AccessibilityNodeInfo>()
                fun visit(node: AccessibilityNodeInfo) {
                    all.add(node)
                    for(i in 0 until node.childCount) node.getChild(i)?.let { visit(it) }
                }
                service.rootInActiveWindow?.let { visit(it) }
                return all
            }
            fun find(name: String, ready: (AccessibilityNodeInfo)->Boolean = { true }): AccessibilityNodeInfo {
                val id=targetContext.packageName+":id/"+name
                repeat(40) {
                    SystemClock.sleep(75)
                    nodes().singleOrNull { it.viewIdResourceName==id }?.takeIf(ready)?.let { return it }
                }
                error("Missing or duplicate node $id: "+nodes().joinToString { "${it.className}:${it.viewIdResourceName}:${it.text}" })
            }
            waitForIdleSync()
            runOnMainSync {
                fun press(code: Int, meta: Int = 0) {
                    val key = KeyEvent(0,0,KeyEvent.ACTION_DOWN,code,0,meta)
                    check(view!!.onKeyDown(code,key))
                }
                press(KeyEvent.KEYCODE_TAB)
                press(KeyEvent.KEYCODE_TAB)
                press(KeyEvent.KEYCODE_TAB, KeyEvent.META_SHIFT_ON)
                press(KeyEvent.KEYCODE_SPACE)
                check(toggle.checked && changes==1)
                press(KeyEvent.KEYCODE_SPACE)
                check(!toggle.checked && changes==2)
                changes=0
            }
            val power=find("power")
            check(nodes().count { it.className=="android.widget.EditText" }==1) { "Native editor count: "+nodes().map { it.className } }
            check(power.className=="android.widget.Switch" && power.isCheckable && !power.isChecked && power.isClickable)
            check(power.text.toString()=="电源" && power.hintText.toString()=="设备电源")
            check(power.performAction(AccessibilityNodeInfo.ACTION_ACCESSIBILITY_FOCUS))
            check(power.performAction(AccessibilityNodeInfo.ACTION_CLICK))
            waitForIdleSync()
            runOnMainSync { check(changes==1 && toggle.checked) }
            find("power") { it.isChecked }
            runOnMainSync { toggle.enabled=false }
            waitForIdleSync()
            find("power") { !it.isEnabled }
            check(!power.performAction(AccessibilityNodeInfo.ACTION_CLICK))
            val volume=find("volume")
            check(volume.className=="android.widget.SeekBar" && volume.rangeInfo.max==1f)
            check(volume.performAction(AccessibilityNodeInfo.AccessibilityAction.ACTION_SET_PROGRESS.id,
                Bundle().apply { putFloat(AccessibilityNodeInfo.ACTION_ARGUMENT_PROGRESS_VALUE,.75f) }))
            waitForIdleSync()
            runOnMainSync { check(commits==1 && kotlin.math.abs(slider.value-.75f)<.001f) }
            val scroll=find("line_0").parent
            check(scroll.isScrollable && scroll.performAction(AccessibilityNodeInfo.ACTION_SCROLL_FORWARD))
            SystemClock.sleep(800)
            check(nodes().none { it.viewIdResourceName==targetContext.packageName+":id/line_0" })
            result.putString("result","PASS: resource IDs, labels, native editor, focus, disabled switch, slider commit, scroll hierarchy")
            finish(Activity.RESULT_OK,result)
        } catch(ex: Throwable) {
            result.putString("error",ex.stackTraceToString());finish(Activity.RESULT_CANCELED,result)
        } finally {
            runOnMainSync { view?.close(); activity?.finish() }
        }
    }
}
