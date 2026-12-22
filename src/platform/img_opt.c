#include "platform/img_opt.h"
#include "platform/vita_sys.h"
#include "core/types.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <setjmp.h>
#include <png.h>
#include <jpeglib.h>

typedef struct {
    struct jpeg_error_mgr pub;
    jmp_buf env;
} JpgErr;

static void jpg_err_exit(j_common_ptr cinfo) {
    JpgErr *e = (JpgErr *)cinfo->err;
    longjmp(e->env, 1);
}

static bool has_ext_ci(const char *path, const char *ext) {
    size_t pl = strlen(path), el = strlen(ext);
    return pl >= el && strcasecmp(path + pl - el, ext) == 0;
}

static void get_caps_for_path(const char *path, int *max_w, int *max_h, bool *keep_png, int *skip_bytes) {
    *max_w = 512; *max_h = 512; *keep_png = false; *skip_bytes = 350 * 1024;
    if (strstr(path, "/LOGOS/")) {
        *max_w = 640; *max_h = 280; *keep_png = true; *skip_bytes = 350 * 1024;
    } else if (strstr(path, "/BACKGROUNDS/")) {
        *max_w = 960; *max_h = 544; *keep_png = false; *skip_bytes = 380 * 1024;
    } else if (strstr(path, "_cart.")) {
        *max_w = 512; *max_h = 512; *keep_png = true; *skip_bytes = 350 * 1024;
    } else if (strstr(path, "_wide")) {
        *max_w = 920; *max_h = 430; *keep_png = false; *skip_bytes = 350 * 1024;
    }
}

static bool read_header_dims(const uint8_t *buf, size_t sz, bool *is_png, bool *is_jpg, int *w, int *h) {
    *is_png = *is_jpg = false; *w = *h = 0;
    if (sz >= 24 && buf[0] == 0x89 && buf[1] == 0x50 && buf[2] == 0x4E && buf[3] == 0x47) {
        *is_png = true;
        *w = ((int)buf[16] << 24) | ((int)buf[17] << 16) | ((int)buf[18] << 8) | (int)buf[19];
        *h = ((int)buf[20] << 24) | ((int)buf[21] << 16) | ((int)buf[22] << 8) | (int)buf[23];
        return (*w > 0 && *h > 0);
    }
    if (sz >= 4 && buf[0] == 0xFF && buf[1] == 0xD8) {
        *is_jpg = true;
        size_t pos = 2;
        while (pos + 9 < sz) {
            if (buf[pos] != 0xFF) { pos++; continue; }
            uint8_t m = buf[pos + 1];
            if (m == 0xFF) { pos++; continue; }
            if (m == 0xD8 || m == 0xD9) { pos += 2; continue; }
            size_t slen = ((size_t)buf[pos + 2] << 8) | (size_t)buf[pos + 3];
            if (slen < 2 || pos + 2 + slen > sz) break;
            if ((m >= 0xC0 && m <= 0xC3) || (m >= 0xC5 && m <= 0xC7) ||
                (m >= 0xC9 && m <= 0xCB) || (m >= 0xCD && m <= 0xCF)) {
                if (pos + 9 < sz) {
                    *h = ((int)buf[pos + 5] << 8) | (int)buf[pos + 6];
                    *w = ((int)buf[pos + 7] << 8) | (int)buf[pos + 8];
                    return (*w > 0 && *h > 0);
                }
                break;
            }
            pos += 2 + slen;
        }
    }
    return false;
}

typedef struct { const uint8_t *data; size_t size; size_t pos; } MemReader;
static void mem_png_read(png_structp png_ptr, png_bytep out, png_size_t count) {
    MemReader *mr = (MemReader *)png_get_io_ptr(png_ptr);
    if (mr->pos + count > mr->size) { png_error(png_ptr, "eof"); return; }
    memcpy(out, mr->data + mr->pos, count);
    mr->pos += count;
}

static uint8_t *decode_png_rgba(const uint8_t *buf, size_t sz, int *ow, int *oh) {
    png_structp pp = png_create_read_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, NULL);
    if (!pp) return NULL;
    png_infop ip = png_create_info_struct(pp);
    if (!ip) { png_destroy_read_struct(&pp, NULL, NULL); return NULL; }
    uint8_t *rgba = NULL;
    png_bytep *rows = NULL;
    if (setjmp(png_jmpbuf(pp))) {
        free(rows); free(rgba);
        png_destroy_read_struct(&pp, &ip, NULL);
        return NULL;
    }
    MemReader mr = { buf, sz, 0 };
    png_set_read_fn(pp, &mr, mem_png_read);
    png_read_info(pp, ip);
    png_uint_32 w = png_get_image_width(pp, ip);
    png_uint_32 h = png_get_image_height(pp, ip);
    int ct = png_get_color_type(pp, ip);
    int bd = png_get_bit_depth(pp, ip);
    if (w == 0 || h == 0 || w > 4096 || h > 4096) {
        png_destroy_read_struct(&pp, &ip, NULL);
        return NULL;
    }
    if (bd == 16) png_set_strip_16(pp);
    if (ct == PNG_COLOR_TYPE_PALETTE) png_set_palette_to_rgb(pp);
    if (ct == PNG_COLOR_TYPE_GRAY && bd < 8) png_set_expand_gray_1_2_4_to_8(pp);
    if (png_get_valid(pp, ip, PNG_INFO_tRNS)) png_set_tRNS_to_alpha(pp);
    if (ct == PNG_COLOR_TYPE_RGB || ct == PNG_COLOR_TYPE_GRAY || ct == PNG_COLOR_TYPE_PALETTE)
        png_set_filler(pp, 0xFF, PNG_FILLER_AFTER);
    if (ct == PNG_COLOR_TYPE_GRAY || ct == PNG_COLOR_TYPE_GRAY_ALPHA)
        png_set_gray_to_rgb(pp);
    png_read_update_info(pp, ip);
    rgba = (uint8_t *)malloc((size_t)w * (size_t)h * 4);
    rows = (png_bytep *)malloc((size_t)h * sizeof(png_bytep));
    if (!rgba || !rows) {
        free(rows); free(rgba);
        png_destroy_read_struct(&pp, &ip, NULL);
        return NULL;
    }
    for (png_uint_32 y = 0; y < h; y++) rows[y] = rgba + (size_t)y * w * 4;
    png_read_image(pp, rows);
    png_read_end(pp, NULL);
    free(rows);
    png_destroy_read_struct(&pp, &ip, NULL);
    *ow = (int)w; *oh = (int)h;
    return rgba;
}

static uint8_t *decode_jpg_rgba(const uint8_t *buf, size_t sz, int max_w, int max_h, int *ow, int *oh) {
    struct jpeg_decompress_struct cinfo;
    JpgErr jerr;
    memset(&cinfo, 0, sizeof(cinfo));
    cinfo.err = jpeg_std_error(&jerr.pub);
    jerr.pub.error_exit = jpg_err_exit;
    uint8_t *rgba = NULL;
    if (setjmp(jerr.env)) {
        free(rgba);
        jpeg_destroy_decompress(&cinfo);
        return NULL;
    }
    jpeg_create_decompress(&cinfo);
    jpeg_mem_src(&cinfo, buf, (unsigned long)sz);
    if (jpeg_read_header(&cinfo, TRUE) != JPEG_HEADER_OK) {
        jpeg_destroy_decompress(&cinfo);
        return NULL;
    }
    int denom = 1;
    while (denom < 8 && (int)(cinfo.image_width / (unsigned)(denom * 2)) >= max_w &&
           (int)(cinfo.image_height / (unsigned)(denom * 2)) >= max_h) {
        denom *= 2;
    }
    cinfo.scale_num = 1;
    cinfo.scale_denom = (unsigned)denom;
    cinfo.out_color_space = JCS_RGB;
    jpeg_start_decompress(&cinfo);
    int w = (int)cinfo.output_width;
    int h = (int)cinfo.output_height;
    if (w <= 0 || h <= 0 || w > 4096 || h > 4096) {
        jpeg_destroy_decompress(&cinfo);
        return NULL;
    }
    rgba = (uint8_t *)malloc((size_t)w * (size_t)h * 4);
    uint8_t *line = (uint8_t *)malloc((size_t)w * 3);
    if (!rgba || !line) {
        free(line); free(rgba);
        jpeg_destroy_decompress(&cinfo);
        return NULL;
    }
    while ((int)cinfo.output_scanline < h) {
        int y = (int)cinfo.output_scanline;
        JSAMPROW row[1] = { line };
        jpeg_read_scanlines(&cinfo, row, 1);
        uint8_t *dst = rgba + (size_t)y * w * 4;
        for (int x = 0; x < w; x++) {
            dst[x * 4 + 0] = line[x * 3 + 0];
            dst[x * 4 + 1] = line[x * 3 + 1];
            dst[x * 4 + 2] = line[x * 3 + 2];
            dst[x * 4 + 3] = 255;
        }
    }
    free(line);
    jpeg_finish_decompress(&cinfo);
    jpeg_destroy_decompress(&cinfo);
    *ow = w; *oh = h;
    return rgba;
}

static uint8_t *resize_rgba(uint8_t *src, int sw, int sh, int max_w, int max_h, int *ow, int *oh) {
    if (sw <= max_w && sh <= max_h) { *ow = sw; *oh = sh; return src; }
    float scx = (float)max_w / (float)sw;
    float scy = (float)max_h / (float)sh;
    float sc = scx < scy ? scx : scy;
    int dw = (int)((float)sw * sc + 0.5f);
    int dh = (int)((float)sh * sc + 0.5f);
    if (dw < 1) dw = 1;
    if (dh < 1) dh = 1;
    uint8_t *dst = (uint8_t *)malloc((size_t)dw * (size_t)dh * 4);
    if (!dst) { *ow = sw; *oh = sh; return src; }
    for (int y = 0; y < dh; y++) {
        float sy = ((float)y + 0.5f) * (float)sh / (float)dh - 0.5f;
        int y0 = (int)sy; if (y0 < 0) y0 = 0;
        int y1 = y0 + 1; if (y1 >= sh) y1 = sh - 1;
        float fy = sy - (float)y0; if (fy < 0.0f) fy = 0.0f;
        for (int x = 0; x < dw; x++) {
            float sx = ((float)x + 0.5f) * (float)sw / (float)dw - 0.5f;
            int x0 = (int)sx; if (x0 < 0) x0 = 0;
            int x1 = x0 + 1; if (x1 >= sw) x1 = sw - 1;
            float fx = sx - (float)x0; if (fx < 0.0f) fx = 0.0f;
            const uint8_t *p00 = src + ((size_t)y0 * sw + x0) * 4;
            const uint8_t *p10 = src + ((size_t)y0 * sw + x1) * 4;
            const uint8_t *p01 = src + ((size_t)y1 * sw + x0) * 4;
            const uint8_t *p11 = src + ((size_t)y1 * sw + x1) * 4;
            uint8_t *out = dst + ((size_t)y * dw + x) * 4;
            for (int c = 0; c < 4; c++) {
                float top = p00[c] * (1.0f - fx) + p10[c] * fx;
                float bot = p01[c] * (1.0f - fx) + p11[c] * fx;
                int v = (int)(top * (1.0f - fy) + bot * fy + 0.5f);
                out[c] = (uint8_t)(v < 0 ? 0 : (v > 255 ? 255 : v));
            }
        }
    }
    free(src);
    *ow = dw; *oh = dh;
    return dst;
}

static bool rgba_has_alpha(const uint8_t *rgba, int w, int h) {
    size_t n = (size_t)w * (size_t)h;
    for (size_t i = 0; i < n; i++) {
        if (rgba[i * 4 + 3] < 250) return true;
    }
    return false;
}

static bool write_jpg_file(const char *path, const uint8_t *rgba, int w, int h, int quality) {
    FILE *fp = fopen(path, "wb");
    if (!fp) return false;
    struct jpeg_compress_struct cinfo;
    JpgErr jerr;
    memset(&cinfo, 0, sizeof(cinfo));
    cinfo.err = jpeg_std_error(&jerr.pub);
    jerr.pub.error_exit = jpg_err_exit;
    uint8_t *line = (uint8_t *)malloc((size_t)w * 3);
    if (!line || setjmp(jerr.env)) {
        free(line);
        jpeg_destroy_compress(&cinfo);
        fclose(fp);
        sys_delete_file(path);
        return false;
    }
    jpeg_create_compress(&cinfo);
    jpeg_stdio_dest(&cinfo, fp);
    cinfo.image_width = (JDIMENSION)w;
    cinfo.image_height = (JDIMENSION)h;
    cinfo.input_components = 3;
    cinfo.in_color_space = JCS_RGB;
    jpeg_set_defaults(&cinfo);
    jpeg_set_quality(&cinfo, quality, TRUE);
    jpeg_start_compress(&cinfo, TRUE);
    for (int y = 0; y < h; y++) {
        const uint8_t *src = rgba + (size_t)y * w * 4;
        for (int x = 0; x < w; x++) {
            line[x * 3 + 0] = src[x * 4 + 0];
            line[x * 3 + 1] = src[x * 4 + 1];
            line[x * 3 + 2] = src[x * 4 + 2];
        }
        JSAMPROW row[1] = { line };
        jpeg_write_scanlines(&cinfo, row, 1);
    }
    jpeg_finish_compress(&cinfo);
    jpeg_destroy_compress(&cinfo);
    free(line);
    fclose(fp);
    return true;
}

static bool write_png_file(const char *path, const uint8_t *rgba, int w, int h) {
    FILE *fp = fopen(path, "wb");
    if (!fp) return false;
    png_structp pp = png_create_write_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, NULL);
    if (!pp) { fclose(fp); return false; }
    png_infop ip = png_create_info_struct(pp);
    if (!ip) { png_destroy_write_struct(&pp, NULL); fclose(fp); return false; }
    if (setjmp(png_jmpbuf(pp))) {
        png_destroy_write_struct(&pp, &ip);
        fclose(fp);
        sys_delete_file(path);
        return false;
    }
    png_init_io(pp, fp);
    png_set_IHDR(pp, ip, (png_uint_32)w, (png_uint_32)h, 8, PNG_COLOR_TYPE_RGBA,
                 PNG_INTERLACE_NONE, PNG_COMPRESSION_TYPE_DEFAULT, PNG_FILTER_TYPE_DEFAULT);
    png_set_compression_level(pp, 4);
    png_write_info(pp, ip);
    for (int y = 0; y < h; y++) {
        png_write_row(pp, (png_bytep)(rgba + (size_t)y * w * 4));
    }
    png_write_end(pp, NULL);
    png_destroy_write_struct(&pp, &ip);
    fclose(fp);
    return true;
}

bool img_optimize_for_path(const char *path, int64_t *out_saved_bytes) {
    if (out_saved_bytes) *out_saved_bytes = 0;
    if (!path || !path[0]) return false;
    if (!strstr(path, "/COVERS/") && !strstr(path, "/BACKGROUNDS/") && !strstr(path, "/LOGOS/"))
        return false;
    int max_w, max_h, skip_bytes;
    bool keep_png;
    get_caps_for_path(path, &max_w, &max_h, &keep_png, &skip_bytes);
    int64_t orig_sz = sys_file_size(path);
    if (orig_sz <= 0 || orig_sz > 12 * 1024 * 1024) return false;
    size_t sz = 0;
    uint8_t *buf = (uint8_t *)sys_read_file_all(path, &sz);
    if (!buf || sz < 24) { free(buf); return false; }
    bool is_png = false, is_jpg = false;
    int iw = 0, ih = 0;
    if (!read_header_dims(buf, sz, &is_png, &is_jpg, &iw, &ih)) { free(buf); return false; }
    if (iw <= max_w && ih <= max_h && orig_sz <= (int64_t)skip_bytes) {
        free(buf);
        return false;
    }
    int dw = 0, dh = 0;
    uint8_t *rgba = is_png ? decode_png_rgba(buf, sz, &dw, &dh)
                           : decode_jpg_rgba(buf, sz, max_w, max_h, &dw, &dh);
    free(buf);
    if (!rgba) return false;
    bool has_a = is_png && rgba_has_alpha(rgba, dw, dh);
    int rw = 0, rh = 0;
    rgba = resize_rgba(rgba, dw, dh, max_w, max_h, &rw, &rh);
    bool save_as_jpg = (!keep_png && !has_a);
    char dst[512];
    snprintf(dst, sizeof(dst), "%s", path);
    bool changing_ext = false;
    if (save_as_jpg && has_ext_ci(path, ".png")) {
        size_t dl = strlen(dst);
        if (dl > 4) strcpy(dst + dl - 4, ".jpg");
        changing_ext = true;
    }
    char tmp[544];
    snprintf(tmp, sizeof(tmp), "%s.opt", dst);
    bool ok = save_as_jpg ? write_jpg_file(tmp, rgba, rw, rh, 88)
                          : write_png_file(tmp, rgba, rw, rh);
    free(rgba);
    if (!ok) { sys_delete_file(tmp); return false; }
    int64_t new_sz = sys_file_size(tmp);
    if (new_sz <= 0 || (new_sz >= orig_sz && rw == dw && rh == dh && !changing_ext)) {
        sys_delete_file(tmp);
        return false;
    }
    if (new_sz >= orig_sz && changing_ext) {
        sys_delete_file(tmp);
        return false;
    }
    sys_delete_file(dst);
    if (!sys_rename(tmp, dst)) {
        sys_copy_file(tmp, dst);
        sys_delete_file(tmp);
    }
    if (changing_ext && strcmp(dst, path) != 0) sys_delete_file(path);
    if (out_saved_bytes) *out_saved_bytes = orig_sz - new_sz;
    return true;
}
