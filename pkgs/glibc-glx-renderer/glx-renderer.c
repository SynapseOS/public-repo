// Report only the renderer of a current GLX context. Never infer acceleration from its name.
#include <GL/glx.h>
#include <stdio.h>
#include <string.h>

static int has_extension(const char *extensions, const char *name) {
    size_t n = strlen(name);
    if (!extensions) return 0;
    for (const char *p = extensions; (p = strstr(p, name)); p += n) {
        if ((p == extensions || p[-1] == ' ') && (p[n] == ' ' || !p[n])) return 1;
    }
    return 0;
}

int main(void) {
    Display *display = XOpenDisplay(NULL);
    if (!display) return 1;
    int screen = DefaultScreen(display), rc = 1;
    Window root = RootWindow(display, screen), window = None;
    XSetWindowAttributes wa = {0};
    GLXContext context = NULL;
    int attrs[] = { GLX_RGBA, GLX_DOUBLEBUFFER, None };
    XVisualInfo *visual = glXChooseVisual(display, screen, attrs);
    if (!visual) goto out;
    context = glXCreateContext(display, visual, NULL, True);
    if (!context) goto out;
    wa.colormap = XCreateColormap(display, root, visual->visual, AllocNone);
    if (!wa.colormap) goto out;
    window = XCreateWindow(display, root, 0, 0, 64, 64, 0, visual->depth,
        InputOutput, visual->visual, CWColormap | CWBorderPixel, &wa);
    if (!window || !glXMakeCurrent(display, window, context)) goto out;

    const GLubyte *renderer = glGetString(GL_RENDERER);
    if (renderer && *renderer) {
        if (has_extension(glXQueryExtensionsString(display, screen), "GLX_MESA_query_renderer")) {
            PFNGLXQUERYCURRENTRENDERERINTEGERMESAPROC query =
                (PFNGLXQUERYCURRENTRENDERERINTEGERMESAPROC)
                glXGetProcAddressARB((const GLubyte *)"glXQueryCurrentRendererIntegerMESA");
            unsigned int value;
            if (query && query(GLX_RENDERER_VENDOR_ID_MESA, &value))
                printf("Vendor: Mesa (0x%x)\n", value);
            if (query && query(GLX_RENDERER_ACCELERATED_MESA, &value))
                printf("Accelerated: %s\n", value ? "yes" : "no");
        }
        printf("OpenGL renderer string: %s\n", renderer);
        rc = 0;
    }
    if (!glXMakeCurrent(display, None, NULL)) rc = 1;
out:
    if (context) glXDestroyContext(display, context);
    if (window) XDestroyWindow(display, window);
    if (wa.colormap) XFreeColormap(display, wa.colormap);
    if (visual) XFree(visual);
    XCloseDisplay(display);
    return rc;
}
