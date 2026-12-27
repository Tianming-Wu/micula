# JNI method names and Canvas bridge signatures are part of the native ABI.
-keep class dev.micula.Native { *; }
-keep class dev.micula.CanvasBackend { *; }

-keepclassmembers class dev.micula.MiculaView { void copyMiculaText(java.lang.String); void syncCppField(...); }
