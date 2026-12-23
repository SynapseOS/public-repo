// Логический режим рабочего стола. Копируем с сохранением пропорций в
// существующий scanout, не меняя размер или срок жизни отображения fb0.
static bool desk_scale_frame(struct wlr_output *out, struct wlr_buffer *buf) {
    int w = buf->width, h = buf->height;
    int dw = synapse_fb_width, dh = synapse_fb_height;
    if (synapse_kms.fd >= 0 || synapse_fb_modeset || w < 1 || h < 1 ||
        w > dw || h > dh || !synapse_fb_restore_scanout()) return false;
    void *pixels = NULL;
    uint32_t format;
    size_t stride;
    bool direct = wlr_buffer_begin_data_ptr_access(buf, WLR_BUFFER_DATA_PTR_ACCESS_READ, &pixels, &format, &stride);
    if (direct && (!pixels || stride < (size_t)w * 4 || stride > INT32_MAX || (stride & 3) ||
        (format != DRM_FORMAT_XRGB8888 && format != DRM_FORMAT_ARGB8888))) {
        wlr_buffer_end_data_ptr_access(buf);
        direct = false;
    }
    if (!direct) {
        if (w > INT32_MAX / 4) return false;
        stride = (size_t)w * 4;
        if ((size_t)h > SIZE_MAX / stride) return false;
        // Прямоугольник начинается в (0,0) и занимает всю строку. readback
        // пишет в целевой буфер без промежуточного копирования и realloc.
        size_t bytes = stride * h;
        if (bytes > synapse_fb_readback_capacity) {
            void *next = realloc(synapse_fb_readback_pixels, bytes);
            if (!next) return false;
            synapse_fb_readback_pixels = next;
            synapse_fb_readback_capacity = bytes;
        }
        pixels = synapse_fb_readback_pixels;
        pixman_box32_t box = {0, 0, w, h};
        if (!synapse_fb_readback(out->renderer, buf, &box, 1, false, pixels, stride)) return false;
    }
    int tw = dw, th = (int)((int64_t)dw * h / w);
    if (th > dh) {
        th = dh;
        tw = (int)((int64_t)dh * w / h);
    }
    pixman_image_t *src = pixman_image_create_bits(PIXMAN_x8r8g8b8, w, h, pixels, stride);
    pixman_image_t *dst = pixman_image_create_bits(PIXMAN_x8r8g8b8, dw, dh,
        (uint32_t *)synapse_fb_pixels, synapse_fb_stride);
    pixman_transform_t transform;
    pixman_transform_init_scale(&transform, pixman_double_to_fixed((double)w/tw),
        pixman_double_to_fixed((double)h/th));
    bool ok = src && dst && pixman_image_set_transform(src, &transform);
    if (ok) {
        if (tw != dw || th != dh) memset(synapse_fb_pixels, 0, (size_t)dh * synapse_fb_stride);
        pixman_image_set_filter(src, PIXMAN_FILTER_BILINEAR, NULL, 0);
        pixman_image_set_repeat(src, PIXMAN_REPEAT_PAD);
        pixman_image_composite32(PIXMAN_OP_SRC, src, NULL, dst, 0, 0, 0, 0,
            (dw-tw)/2, (dh-th)/2, tw, th);
    }
    if (src) pixman_image_unref(src);
    if (dst) pixman_image_unref(dst);
    if (direct) wlr_buffer_end_data_ptr_access(buf);
    struct synapse_fb_dirty_rect rect = {.width=dw, .height=dh};
    return ok && !ioctl(synapse_fb_fd, 0x4621, &rect) && !ioctl(synapse_fb_fd, 0x4622, 0);
}

static bool desk_scale(struct wlr_output *out, struct wlr_buffer *buf) {
    static int last_w, last_h;
    static bool last_ok;
    bool ok = desk_scale_frame(out, buf);
    if (last_ok != ok || buf->width != last_w || buf->height != last_h) {
        wlr_log(ok ? WLR_INFO : WLR_ERROR, "SYNAPSE_DISPLAY scale source=%dx%d target=%ux%u presented=%d",
            buf->width, buf->height, synapse_fb_width, synapse_fb_height, ok);
        last_w = buf->width;
        last_h = buf->height;
        last_ok = ok;
    }
    return ok;
}
