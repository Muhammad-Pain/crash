/* Только для проверки телефонных шейдеров на компьютере (OpenGL ES 3 через Mesa).
   raylib ссылается на glDrawBuffersEXT, которой нет в libGLESv2; игра её не использует. */
void glDrawBuffersEXT(int n, const unsigned int* bufs) { (void)n; (void)bufs; }
