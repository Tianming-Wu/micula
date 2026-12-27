package dev.micula

import android.widget.EditText
import android.graphics.RectF

open class MiculaNode internal constructor(internal val view: MiculaView, internal val id: Int) {
    /** Stable, unlocalized resource entry name for accessibility and UI automation. */
    var automationId: String = ""
        set(value) {
            require(value.isEmpty() || value.matches(Regex("[a-zA-Z_][a-zA-Z0-9_]*")))
            view.update(id,40,text=value); field=value
        }
    var accessibleName: String = ""
        set(value) { view.update(id,41,text=value); field=value }
    var accessibleDescription: String = ""
        set(value) { view.update(id,42,text=value); field=value }
    /** Current visual bounds in Android view pixels, after the next layout frame. */
    val bounds: RectF get() = view.nodeBounds(id)
    var enabled: Boolean = true
        set(value) { view.update(id,0,value=if(value)1f else 0f); field=value }
    var visible: Boolean = true
        set(value) { view.update(id,1,value=if(value)1f else 0f); field=value }
}
class MiculaText internal constructor(view: MiculaView,id: Int,text: String) : MiculaNode(view,id) {
    var text: String = text
        set(value) { view.update(id,2,text=value); field=value }
}
class MiculaToggle internal constructor(view: MiculaView,id: Int,checked: Boolean) : MiculaNode(view,id) {
    private var current = checked
    var checked: Boolean
        get() = current
        set(value) { view.update(id,3,value=if(value)1f else 0f); current=value }
    internal fun changed(value: Boolean) { current=value }
}
class MiculaValue internal constructor(view: MiculaView,id: Int,value: Float) : MiculaNode(view,id) {
    private var current = value
    var value: Float
        get() = current
        set(value) { view.update(id,3,value=value); current=value }
    internal fun changed(value: Float) { current=value }
}
enum class ColorPickerLayout { HueSaturation, SaturationValue, WheelTriangle, WheelSquare }
data class MiculaTreeItem(val label: String, val children: List<MiculaTreeItem> = emptyList())

class MiculaList internal constructor(view: MiculaView,id: Int,private val count:Int,selected:Int) : MiculaNode(view,id) {
    private var current=selected
    var selected: Int
        get()=current
        set(value) {
            require(value in -1 until count)
            view.update(id,51,value=value.toFloat())
            current=value
        }
    internal fun changed(index:Int) { current=index }
}

open class MiculaColorPicker internal constructor(view: MiculaView,id: Int,initial:Int,val alphaEnabled:Boolean) : MiculaNode(view,id) {
    private var current=normalize(initial)
    private fun normalize(c:Int)=if(alphaEnabled)c else c or 0xff000000.toInt()
    var color: Int
        get()=current
        set(value) {
            view.update(id,50,text=normalize(value).toUInt().toString(16))
            current=normalize(value)
        }
    internal fun changed(value:Int) { current=value }
}

class MiculaColorPickerButton internal constructor(view:MiculaView,id:Int,initial:Int,alphaEnabled:Boolean)
    : MiculaColorPicker(view,id,initial,alphaEnabled) {
    var isOpen:Boolean
        get()=view.pickerOpen(id)
        set(value) { view.update(id,52,value=if(value)1f else 0f) }
}

enum class ButtonStyle { Accent, Standard, Subtle, Link }
enum class RowAlign { Top, Middle, Bottom, Stretch }
enum class PaneStyle { Fixed, Toggle, Peek, Minimal }
enum class NavigationIcon { None, Home, Settings, Calendar, Folder, Info }

class MiculaNavigation internal constructor(view: MiculaView, id: Int, selected: Int, open: Boolean) : MiculaNode(view,id) {
    private var currentSelection=selected
    private var currentOpen=open
    internal var pageCount=0
    var selected: Int
        get()=currentSelection
        set(value) {
            require(value in 0 until pageCount)
            view.update(id,34,value=value.toFloat());currentSelection=value
            view.dismissKeyboard()
        }
    var paneOpen: Boolean
        get()=currentOpen
        set(value) { view.update(id,31,value=if(value)1f else 0f);currentOpen=value }
    internal fun selectionChanged(value: Int) {currentSelection=value}
    internal fun paneChanged(value: Boolean) {currentOpen=value}
}

/** Pages are retained C++ ScrollViews; selecting one does not rebuild its widgets. */
class MiculaNavigationScope internal constructor(private val navigation: MiculaNavigation) {
    fun page(title: String, icon: NavigationIcon = NavigationIcon.None, footer: Boolean = false,
             content: MiculaScope.() -> Unit): MiculaScope {
        val page=navigation.view.add(navigation.id,19,title,icon.name,min=if(footer)1f else 0f)
        navigation.pageCount++
        return MiculaScope(navigation.view,page).also(content)
    }
}

/** Builders create the same C++ widgets used on Windows. Captured node objects
 * update that retained tree; setContent invalidates objects from the old tree.
 */
class MiculaScope internal constructor(view: MiculaView,id: Int) : MiculaNode(view,id) {
    /** Use as the sole top-level node in setContent. Normal pages precede footer pages. */
    fun navigationView(selected: Int = 0, paneStyle: PaneStyle = PaneStyle.Toggle,
                       paneOpen: Boolean = true, openPaneWidth: Float = 320f,
                       onSelect: (Int) -> Unit = {}, onPaneToggle: (Boolean) -> Unit = {},
                       content: MiculaNavigationScope.() -> Unit): MiculaNavigation {
        require(openPaneWidth.isFinite() && openPaneWidth>=48f)
        val node=MiculaNavigation(view,view.add(id,18),selected,paneOpen)
        view.update(node.id,30,value=paneStyle.ordinal.toFloat())
        view.update(node.id,32,value=openPaneWidth)
        view.update(node.id,31,value=if(paneOpen)1f else 0f)
        view.listen(node.id) {kind,value ->
            if(kind==5) {
                node.selectionChanged(value.toInt());view.dismissKeyboard();onSelect(value.toInt())
            } else if(kind==6) {node.paneChanged(value!=0f);onPaneToggle(value!=0f)}
        }
        MiculaNavigationScope(node).content()
        require(node.pageCount>0 && selected in 0 until node.pageCount)
        node.selected=selected
        return node
    }
    fun column(padding: Float = 0f, gap: Float = 4f, maxWidth: Float = 0f, content: MiculaScope.() -> Unit): MiculaScope {
        val node=MiculaScope(view,view.add(id,1))
        view.update(node.id,10,value=padding); view.update(node.id,11,value=gap); view.update(node.id,12,value=maxWidth)
        node.content(); return node
    }
    fun row(align: RowAlign = RowAlign.Middle, gap: Float = 8f, content: MiculaScope.() -> Unit): MiculaScope {
        val node=MiculaScope(view,view.add(id,2))
        view.update(node.id,13,value=align.ordinal.toFloat());view.update(node.id,14,value=gap)
        node.content();return node
    }
    fun label(text: String): MiculaText = MiculaText(view,view.add(id,3,text),text)
    fun heading(text: String): MiculaText = MiculaText(view,view.add(id,4,text),text)
    fun pageTitle(text: String): MiculaText = MiculaText(view,view.add(id,17,text),text)
    fun button(text: String, style: ButtonStyle = ButtonStyle.Standard, onClick: () -> Unit): MiculaNode {
        val node=view.add(id,5,text,value=style.ordinal.toFloat())
        view.listen(node) { _,_ -> onClick() }; return MiculaNode(view,node)
    }
    fun toggle(text: String = "", checked: Boolean = false, onChange: (Boolean) -> Unit = {}): MiculaToggle = booleanControl(6,text,checked,onChange)
    fun checkBox(text: String, checked: Boolean = false, onChange: (Boolean) -> Unit = {}): MiculaToggle = booleanControl(7,text,checked,onChange)
    private fun booleanControl(type: Int,text: String,checked: Boolean,onChange: (Boolean) -> Unit): MiculaToggle {
        val node=MiculaToggle(view,view.add(id,type,text,value=if(checked)1f else 0f),checked)
        view.listen(node.id) { _,v -> node.changed(v!=0f); onChange(v!=0f) }; return node
    }
    fun slider(value: Float = 0f,min: Float = 0f,max: Float = 1f,step: Float = .01f,onCommit: (Float) -> Unit = {},onChange: (Float) -> Unit = {}): MiculaValue {
        require(max>min && step>0 && value in min..max)
        val node=MiculaValue(view,view.add(id,8,value=value,min=min,max=max,step=step),value)
        view.listen(node.id) { kind,v -> node.changed(v); if(kind==4)onCommit(v) else onChange(v) }; return node
    }
    fun progress(value: Float = 0f,indeterminate: Boolean = false): MiculaValue =
        MiculaValue(view,view.add(id,9,value=value,min=if(indeterminate)1f else 0f),value)
    fun progressRing(value: Float = 0f,indeterminate: Boolean = false): MiculaValue =
        MiculaValue(view,view.add(id,10,value=value,min=if(indeterminate)1f else 0f),value)
    fun card(title: String = "",detail: String = "",content: MiculaScope.() -> Unit = {}): MiculaScope =
        MiculaScope(view,view.add(id,11,title,detail)).also(content)
    fun cardGroup(content: MiculaScope.() -> Unit): MiculaScope = MiculaScope(view,view.add(id,12)).also(content)
    fun expander(title: String,detail: String = "",expanded: Boolean = false,onExpanded: (Boolean) -> Unit = {},content: MiculaScope.() -> Unit): MiculaScope {
        val node=MiculaScope(view,view.add(id,13,title,detail,value=if(expanded)1f else 0f))
        view.listen(node.id) { _,v -> onExpanded(v!=0f) };node.content();return node
    }
    fun dropDown(options: List<String>,selected: Int = 0,onChange: (Int) -> Unit = {}): MiculaNode = choice(14,options,selected,onChange)
    fun segmented(options: List<String>,selected: Int = 0,onChange: (Int) -> Unit = {}): MiculaNode = choice(15,options,selected,onChange)
    private fun choice(type: Int,options: List<String>,selected: Int,onChange: (Int) -> Unit): MiculaNode {
        require(options.isNotEmpty() && selected in options.indices)
        val node=view.add(id,type,options=options.toTypedArray(),value=selected.toFloat())
        view.listen(node) { _,v -> onChange(v.toInt()) }; return MiculaNode(view,node)
    }
    /** Native Android edit control placed by the C++ layout. Uses Android's IME,
     * clipboard and accessibility. This is not yet the Windows C++ TextBox port.
     */
    /** Single selection. -1 means no row is selected. */
    fun listView(items:List<String>,height:Float=240f,selected:Int=-1,onSelect:(Int)->Unit={}):MiculaList {
        require(height.isFinite() && height>0 && selected in -1 until items.size)
        val key=view.add(id,20,options=items.toTypedArray(),value=height,min=selected.toFloat())
        val node=MiculaList(view,key,items.size,selected)
        view.listen(key){ _,v -> node.changed(v.toInt()); onSelect(v.toInt()) }
        return node
    }
    /** Callbacks receive the original item, independent of expansion and visible row order. */
    fun treeView(items:List<MiculaTreeItem>,height:Float=240f,expanded:Boolean=false,
                 onExpand:(MiculaTreeItem,Boolean)->Unit={_,_->},onSelect:(MiculaTreeItem)->Unit={}):MiculaNode {
        require(height.isFinite() && height>0)
        val rows=mutableListOf<MiculaTreeItem>()
        val data=mutableListOf<String>()
        fun visit(item:MiculaTreeItem,depth:Int) {
            require(depth<=128)
            rows.add(item); data.add(depth.toString()); data.add(item.label)
            item.children.forEach { visit(it,depth+1) }
        }
        items.forEach { visit(it,0) }
        val key=view.add(id,21,options=data.toTypedArray(),value=height,min=if(expanded)1f else 0f)
        view.listen(key){ kind,v -> rows.getOrNull(v.toInt())?.let { if(kind==7) onSelect(it) else onExpand(it,kind==8) } }
        return MiculaNode(view,key)
    }
    /** Colors are packed Android ARGB integers, including callback values. */
    fun colorPicker(color:Int=android.graphics.Color.RED,alphaEnabled:Boolean=false,
                    layout:ColorPickerLayout=ColorPickerLayout.HueSaturation,withInputs:Boolean=false,
                    onCommit:(Int)->Unit={},onChange:(Int)->Unit={}):MiculaColorPicker {
        val key=view.add(id,22,text=color.toUInt().toString(16),value=layout.ordinal.toFloat(),
            min=if(alphaEnabled)1f else 0f,max=if(withInputs)1f else 0f)
        val node=MiculaColorPicker(view,key,color,alphaEnabled)
        view.listenColor(key){kind,v -> node.changed(v); if(kind==10)onChange(v) else onCommit(v)}
        return node
    }
    /** Opens the editor in the current Micula surface. Colors use Android ARGB. */
    fun colorPickerButton(color:Int=android.graphics.Color.RED,alphaEnabled:Boolean=false,
                          layout:ColorPickerLayout=ColorPickerLayout.HueSaturation,withInputs:Boolean=false,
                          onCommit:(Int)->Unit={},onChange:(Int)->Unit={}):MiculaColorPickerButton {
        val key=view.add(id,23,text=color.toUInt().toString(16),value=layout.ordinal.toFloat(),
            min=if(alphaEnabled)1f else 0f,max=if(withInputs)1f else 0f)
        val node=MiculaColorPickerButton(view,key,color,alphaEnabled)
        view.listenColor(key){kind,v -> node.changed(v); if(kind==10)onChange(v) else onCommit(v)}
        return node
    }
    fun textField(text: String = "",hint: String = "",onChange: (String) -> Unit = {}): EditText {
        val node=view.add(id,16)
        return view.field(node,text,hint,onChange)
    }
}
