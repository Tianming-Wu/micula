package dev.micula;

final class Native {
    static { System.loadLibrary("micula_android"); }
    static native void init(Class<?> backend);
    static native void locale(long surface, String tag, boolean simplified);
    static native long create(boolean dark, boolean animations);
    static native void bind(long surface, MiculaView view);
    static native void mount(long surface, String name, String[] environment);
    static native void resume(long surface, boolean resumed);
    static native long edit(long surface,int node,long revision,String text,int anchor,int caret,float x,float y,float extent,float line,boolean commit);
    static native void destroy(long surface);
    static native void clear(long surface);
    static native int add(long surface, int parent, int type, String text, String detail, String[] options, float value, float min, float max, float step);
    static native void update(long surface, int node, int property, String text, float value);
    static native int draw(long surface, CanvasBackend canvas, float width, float height, float dt, float fontScale);
    static native void touch(long surface, int action, float x, float y, float vx, float vy, int tool, int modifiers);
    static native void hover(long surface, boolean active, float x, float y);
    static native void fieldFocus(long surface,int node,boolean focused);
    static native boolean wheel(long surface, float x, float y, float notches, boolean shift);
    static native boolean key(long surface, int key, boolean shift, boolean ctrl, boolean alt);
    static native double[] events(long surface);
    static native boolean hasEditor(long surface, int node);
    static native boolean pickerOpen(long surface, int node);
    static native float[] bounds(long surface, int node);
    static native double[] semantics(long surface);
    static native String attribute(long surface, int node, int key);
    static native boolean accessAction(long surface, int node, int action, float value);
    static native int hitField(long surface, float x, float y);
}
