// Arc создаёт цветной FBO с одним stencil без depth. Если драйвер отверг
// именно эту комбинацию, оставляем тот же объект и точку крепления,
// но запрашиваем восемь бит stencil в упакованном хранилище.
static GLenum synapse_check_framebuffer(GLenum target) {
    const GLenum original = glCheckFramebufferStatus(target);
    if (original != GL_FRAMEBUFFER_UNSUPPORTED || target != GL_FRAMEBUFFER ||
        !GLEW_VERSION_3_0) return original;

    GLint fbo = 0, depth = 0, stencil = 0, color = 0;
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &fbo);
    if (!fbo) return original;
    glGetFramebufferAttachmentParameteriv(target, GL_DEPTH_ATTACHMENT,
        GL_FRAMEBUFFER_ATTACHMENT_OBJECT_TYPE, &depth);
    glGetFramebufferAttachmentParameteriv(target, GL_STENCIL_ATTACHMENT,
        GL_FRAMEBUFFER_ATTACHMENT_OBJECT_TYPE, &stencil);
    glGetFramebufferAttachmentParameteriv(target, GL_COLOR_ATTACHMENT0,
        GL_FRAMEBUFFER_ATTACHMENT_OBJECT_TYPE, &color);
    if (depth != GL_NONE || stencil != GL_RENDERBUFFER || color != GL_TEXTURE)
        return original;

    GLint id = 0, previous = 0, format = 0, samples = 0, w = 0, h = 0;
    glGetFramebufferAttachmentParameteriv(target, GL_STENCIL_ATTACHMENT,
        GL_FRAMEBUFFER_ATTACHMENT_OBJECT_NAME, &id);
    if (!id || !glIsRenderbuffer(id)) return original;
    glGetIntegerv(GL_RENDERBUFFER_BINDING, &previous);
    glBindRenderbuffer(GL_RENDERBUFFER, id);
    glGetRenderbufferParameteriv(GL_RENDERBUFFER, GL_RENDERBUFFER_INTERNAL_FORMAT, &format);
    glGetRenderbufferParameteriv(GL_RENDERBUFFER, GL_RENDERBUFFER_SAMPLES, &samples);
    glGetRenderbufferParameteriv(GL_RENDERBUFFER, GL_RENDERBUFFER_WIDTH, &w);
    glGetRenderbufferParameteriv(GL_RENDERBUFFER, GL_RENDERBUFFER_HEIGHT, &h);
    GLenum result = original;
    if (format == GL_STENCIL_INDEX8 && !samples && w > 0 && h > 0) {
        glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, w, h);
        result = glCheckFramebufferStatus(target);
        fprintf(stderr, "Mindustry: FBO %d stencil S8 -> D24S8 %dx%d status=0x%x\n",
                fbo, w, h, result);
    }
    glBindRenderbuffer(GL_RENDERBUFFER, previous);
    return result;
}
