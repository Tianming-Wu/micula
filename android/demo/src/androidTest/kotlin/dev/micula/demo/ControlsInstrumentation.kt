package dev.micula.demo

import android.app.Activity
import android.app.Instrumentation
import android.content.Intent
import android.graphics.Bitmap
import android.graphics.Canvas
import android.os.Bundle
import android.os.SystemClock
import android.view.MotionEvent
import android.view.accessibility.AccessibilityNodeInfo
import dev.micula.*

class ControlsInstrumentation : Instrumentation() {
    override fun onCreate(arguments: Bundle?) { super.onCreate(arguments); start() }
    override fun onStart() {
        var activity: Activity?=null
        var view: MiculaView?=null
        try {
            val service=uiAutomation
            activity=startActivitySync(Intent(targetContext,MainActivity::class.java).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK))
            lateinit var list:MiculaList
            lateinit var tree:MiculaNode
            var selections=0
            var expanded=false
            var picked=""
            runOnMainSync {
                view=MiculaView(activity)
                activity.setContentView(view)
                view!!.setContent {
                    list=listView(List(10000){"Item $it"},180f) { selections++ }
                    tree=treeView(listOf(MiculaTreeItem("Folder",listOf(MiculaTreeItem("Child")))),180f,
                        onExpand={_,open->expanded=open}) {picked=it.label}
                }
            }
            fun settle() { waitForIdleSync();SystemClock.sleep(400);waitForIdleSync() }
            fun gesture(node:MiculaNode,x:Float,y:Float,move:Float=0f) {
                runOnMainSync {
                    val b=node.bounds
                    val now=SystemClock.uptimeMillis()
                    fun send(action:Int,dy:Float) {
                        val e=MotionEvent.obtain(now,SystemClock.uptimeMillis(),action,b.left+x,b.top+y+dy,0)
                        view!!.dispatchTouchEvent(e); e.recycle()
                    }
                    send(MotionEvent.ACTION_DOWN,0f)
                    if(move!=0f)send(MotionEvent.ACTION_MOVE,move)
                    send(MotionEvent.ACTION_UP,move)
                }
                settle()
            }
            fun find(label:String):AccessibilityNodeInfo? {
                fun walk(node:AccessibilityNodeInfo):AccessibilityNodeInfo? {
                    if(node.text?.toString()==label)return node
                    for(i in 0 until node.childCount)node.getChild(i)?.let{walk(it)?.let{return it}}
                    return null
                }
                return service.rootInActiveWindow?.let {walk(it)}
            }
            settle()
            gesture(list,75f,18f)
            check(list.selected==0&&selections==1){"List tap failed: "+list.selected+" "+selections+" "+list.bounds}
            runOnMainSync { list.selected=2 }
            settle()
            check(selections==1 && find("Item 2")?.isSelected==true){"Programmatic selection"}
            gesture(list,70f,160f,-124f)
            check(selections==1 && find("Item 0")==null){"Pan selected a row or did not scroll"}
            gesture(tree,16f,18f)
            check(expanded){"Tree tap did not expand: "+tree.bounds}
            check(find("Child")?.performAction(AccessibilityNodeInfo.ACTION_CLICK)==true){"Missing child action"}
            settle()
            check(picked=="Child"){"Tree selection: "+picked}
            check(find("Folder")?.performAction(AccessibilityNodeInfo.ACTION_COLLAPSE)==true)
            settle()
            check(!expanded && find("Child")==null)
            for(layout in ColorPickerLayout.entries) {
                lateinit var picker:MiculaColorPicker
                var changes=0
                var committed=0
                runOnMainSync {
                    view!!.setContent {
                        picker=colorPicker(0xff0080ff.toInt(),true,layout,false,
                            onCommit={committed=it}){changes++}
                    }
                }
                settle()
                runOnMainSync {
                    val b=picker.bounds
                    val image=Bitmap.createBitmap(view!!.width,view!!.height,Bitmap.Config.ARGB_8888)
                    view!!.draw(Canvas(image))
                    val colors=mutableSetOf<Int>()
                    for(y in b.top.toInt() until b.bottom.toInt() step 8)
                        for(x in b.left.toInt() until b.right.toInt() step 8)
                            colors.add(image.getPixel(x,y))
                    check(colors.size>100){"Missing gradient: $layout "+colors.size}
                    image.recycle()
                }
                gesture(picker,90f,90f,8f)
                check(changes>0 && committed==picker.color){"Picker gesture: $layout "+picker.bounds+" "+changes}
            }
            lateinit var editable:MiculaColorPicker
            var actual=0
            runOnMainSync {view!!.setContent {
                editable=colorPicker(alphaEnabled=true,withInputs=true,onCommit={actual=it})
            }}
            settle()
            check(view!!.childCount>=4){"Missing native color editors"}
            runOnMainSync {
                val hex=(0 until view!!.childCount).map{view!!.getChildAt(it)}.filterIsInstance<android.widget.EditText>()
                    .first{it.text.startsWith("#")}
                check(hex.requestFocus())
                hex.setText("#12345678")
                view!!.requestFocus()
            }
            settle()
            check(actual==0x78123456 && editable.color==actual){"HEX input: "+actual.toUInt().toString(16)}
            runOnMainSync {editable.color=0x7fabcdef}
            settle()
            check(actual==0x78123456 && editable.color==0x7fabcdef){"Color property echoed commit"}
            check(find("Copy HEX")?.performAction(AccessibilityNodeInfo.ACTION_CLICK)==true){"Missing copy action"}
            settle()
            runOnMainSync {
                val clip=activity.getSystemService(android.content.ClipboardManager::class.java)?.primaryClip
                check(clip?.getItemAt(0)?.text.toString()=="#ABCDEF7F"){"Unexpected clipboard value"}
            }
            lateinit var button:MiculaColorPickerButton
            var commits=0
            runOnMainSync {
                view!!.setContent {
                    button=colorPickerButton(0x7fabcdef,true,ColorPickerLayout.WheelTriangle,true,
                        onCommit={commits++}).apply { accessibleName="Swatch" }
                }
            }
            settle()
            gesture(button,28f,16f)
            runOnMainSync {
                check(button.isOpen && view!!.childCount==5){"Layer did not open: "+view!!.childCount}
                val hex=(0 until view!!.childCount).map{view!!.getChildAt(it)}.filterIsInstance<android.widget.EditText>()
                    .first{it.text.startsWith("#")}
                check(hex.text.toString()=="#ABCDEF7F")
                check(hex.requestFocus())
                hex.setText("#11223388")
                view!!.requestFocus()
            }
            settle()
            check(button.color==0x88112233.toInt() && commits==1){"Layer HEX change was lost"}
            gesture(button,600f,20f)
            fun assertClosed() {
                runOnMainSync { check(!button.isOpen && view!!.childCount==0){"Layer still has "+view!!.childCount+" editors"} }
            }
            assertClosed()
            check(find("Swatch")?.performAction(AccessibilityNodeInfo.ACTION_EXPAND)==true){"Swatch expand action"}
            settle()
            runOnMainSync {
                check(button.isOpen && view!!.childCount==5)
                button.color=0x55667788
            }
            settle()
            check(find("#66778855")!=null && commits==1){"Programmatic update did not reach the open editor"}
            runOnMainSync {
                val back=android.view.KeyEvent.KEYCODE_BACK
                check(view!!.onKeyDown(back,android.view.KeyEvent(android.view.KeyEvent.ACTION_DOWN,back)))
            }
            settle()
            assertClosed()
            runOnMainSync {button.isOpen=true}
            settle()
            runOnMainSync {check(button.isOpen);button.isOpen=false}
            settle()
            assertClosed()
            runOnMainSync {view!!.setContent {button=colorPickerButton()}}
            settle()
            gesture(button,28f,16f)
            runOnMainSync {check(button.isOpen && view!!.childCount==0);view!!.setContent{label("Replaced")}}
            settle()
            check(find("Replaced")!=null)
            finish(Activity.RESULT_OK,Bundle().apply{putString("result","PASS: 10k rows, touch pan, tree selection, virtual actions, four picker layouts, native HEX edit, clipboard, swatch layer lifecycle and Back")})
        } catch(e:Throwable) {
            finish(Activity.RESULT_CANCELED,Bundle().apply{putString("error",e.stackTraceToString())})
        } finally {
            runOnMainSync {view?.close();activity?.finish()}
        }
    }
}
