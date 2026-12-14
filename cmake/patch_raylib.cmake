# Правка raylib 5.5 для Android: контекст OpenGL ES 3, если игра собрана под ES 3.
# Запускается из папки исходников raylib; повторный запуск ничего не меняет.
set(f "src/platforms/rcore_android.c")
if(EXISTS "${f}")
  file(READ "${f}" txt)
  string(REPLACE "EGL_CONTEXT_CLIENT_VERSION, 2," "EGL_CONTEXT_CLIENT_VERSION, (rlGetVersion() == RL_OPENGL_ES_30)? 3 : 2," txt "${txt}")
  file(WRITE "${f}" "${txt}")
endif()

# На Android в OpenGL ES 3 есть glDrawBuffers, а glDrawBuffersEXT в системных библиотеках нет
if(TK_ANDROID)
  set(g "src/rlgl.h")
  file(READ "${g}" txt)
  string(REPLACE "glDrawBuffersEXT(count, buffers);" "glDrawBuffers(count, buffers);" txt "${txt}")
  file(WRITE "${g}" "${txt}")
endif()
