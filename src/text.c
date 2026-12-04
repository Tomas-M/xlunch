#include "xlunch.h"

#ifdef XLUNCH_PANGO
#include <limits.h>
#include <pango/pangocairo.h>
#include <pango/pangofc-font.h>
#include <pango/pangofc-fontmap.h>

// Resolve legacy font filenames using Imlib2's configured search paths.
static char *font_file(const char *name)
{
    static const char *extensions[]={"", ".ttf", ".otf", ".ttc"};
    if (g_file_test(name,G_FILE_TEST_IS_REGULAR)) return g_strdup(name);
    int count;
    char **paths=imlib_list_font_path(&count);
    for (int i=0;i<count;i++)
        for (size_t j=0;j<G_N_ELEMENTS(extensions);j++)
        {
            char *path=g_strconcat(paths[i],"/",name,extensions[j],NULL);
            if (g_file_test(path,G_FILE_TEST_IS_REGULAR)) return path;
            g_free(path);
        }
    return NULL;
}

// Interpret the existing /size suffix as device pixels for both font backends.
static PangoFontDescription *font_description(PangoFontMap *map, const char *spec)
{
    const char *slash=strrchr(spec,'/');
    if (!slash || slash==spec) return NULL;
    char *end;
    double pixels=g_ascii_strtod(slash+1,&end);
    if (*end || !(pixels>0 && pixels<=INT_MAX/PANGO_SCALE)) return NULL;
    g_autofree char *name=g_strndup(spec,slash-spec);
    g_autofree char *file=font_file(name);
    PangoFontDescription *description;
    if (file)
    {
        const FcChar8 *filename=(const FcChar8 *)file;
        FcPattern *pattern=FcFreeTypeQuery(filename,0,NULL,NULL);
        if (!pattern) return NULL;
        FcConfig *config=pango_fc_font_map_get_config(PANGO_FC_FONT_MAP(map));
        description=FcConfigAppFontAddFile(config,filename) ? pango_fc_font_description_from_pattern(pattern,FALSE) : NULL;
        FcPatternDestroy(pattern);
        if (!description) return NULL;
        pango_fc_font_map_config_changed(PANGO_FC_FONT_MAP(map));
    }
    else
    {
        if (strchr(name,'/')) return NULL;
        description=pango_font_description_from_string(name);
    }
    pango_font_description_set_absolute_size(description,pixels*PANGO_SCALE);
    return description;
}

// Cache layouts by font specification and reuse the Fontconfig fallback map.
text_font_t text_font_load(const char *spec)
{
    static GHashTable *fonts;
    static PangoContext *context;
    if (!fonts)
    {
        fonts=g_hash_table_new_full(g_str_hash,g_str_equal,g_free,g_object_unref);
        context=pango_font_map_create_context(pango_cairo_font_map_get_default());
    }
    PangoLayout *font=g_hash_table_lookup(fonts,spec);
    if (!font)
    {
        PangoFontDescription *description=font_description(pango_context_get_font_map(context),spec);
        if (!description) return NULL;
        font=pango_layout_new(context);
        pango_layout_set_font_description(font,description);
        pango_layout_set_single_paragraph_mode(font,TRUE);
        pango_font_description_free(description);
        g_hash_table_insert(fonts,g_strdup(spec),font);
    }
    return g_object_ref(font);
}

// Release the caller's reference while keeping the cached layout available.
void text_font_free(text_font_t font) { g_object_unref(font); }

// Measure the base font for component layout before any text is set.
int text_font_height(text_font_t font)
{
    PangoContext *context=pango_layout_get_context(font);
    PangoFontMetrics *metrics=pango_context_get_metrics(context,pango_layout_get_font_description(font),NULL);
    int height=PANGO_PIXELS_CEIL(pango_font_metrics_get_ascent(metrics)+pango_font_metrics_get_descent(metrics));
    pango_font_metrics_unref(metrics);
    return height;
}

// Keep shaping results when measuring and drawing the same string.
static void shape_text(PangoLayout *font, const char *text)
{
    if (strcmp(pango_layout_get_text(font),text)) pango_layout_set_text(font,text,-1);
}

// Measure the shaped layout, including any fallback fonts.
void text_size(text_font_t font, const char *text, int *width, int *height)
{
    shape_text(font,text);
    pango_layout_get_pixel_size(font,width,height);
}

// Measure or draw the same wrapped layout, including fallback font heights.
int text_wrapped(text_font_t font, int x, int y, const char *text, int width, int lines, int draw)
{
    pango_layout_set_width(font,width*PANGO_SCALE);
    pango_layout_set_height(font,-lines);
    pango_layout_set_wrap(font,PANGO_WRAP_WORD);
    pango_layout_set_ellipsize(font,PANGO_ELLIPSIZE_END);
    pango_layout_set_alignment(font,PANGO_ALIGN_CENTER);
    int height;
    text_size(font,text,NULL,&height);
    if (draw) text_draw(font,x,y,text);
    pango_layout_set_width(font,-1);
    pango_layout_set_height(font,-1);
    pango_layout_set_ellipsize(font,PANGO_ELLIPSIZE_NONE);
    pango_layout_set_alignment(font,PANGO_ALIGN_LEFT);
    return height;
}

// Draw only the ink area and blend it into the current Imlib2 image and clip.
void text_draw(text_font_t font, int x, int y, const char *text)
{
    shape_text(font,text);
    PangoRectangle ink;
    pango_layout_get_pixel_extents(font,&ink,NULL);
    if (ink.width<=0 || ink.height<=0) return;

    Imlib_Image target=imlib_context_get_image(),glyphs=imlib_create_image(ink.width,ink.height);
    if (!glyphs) return;
    imlib_context_set_image(glyphs);
    imlib_image_set_has_alpha(1);
    DATA32 *pixels=imlib_image_get_data();
    size_t count=(size_t)ink.width*ink.height;
    memset(pixels,0,count*sizeof(*pixels));
    cairo_surface_t *surface=cairo_image_surface_create_for_data((unsigned char *)pixels,CAIRO_FORMAT_ARGB32,
        ink.width,ink.height,cairo_format_stride_for_width(CAIRO_FORMAT_ARGB32,ink.width));
    cairo_t *cr=cairo_create(surface);
    int r,g,b,a;
    imlib_context_get_color(&r,&g,&b,&a);
    cairo_set_source_rgba(cr,r/255.0,g/255.0,b/255.0,a/255.0);
    cairo_move_to(cr,-ink.x,-ink.y);
    pango_cairo_show_layout(cr,font);
    cairo_destroy(cr);
    cairo_surface_flush(surface);
    cairo_surface_destroy(surface);

    // Cairo uses premultiplied pixels and Imlib2 expects straight alpha.
    for (size_t i=0;i<count;i++)
    {
        unsigned alpha=pixels[i]>>24;
        if (!alpha || alpha==255) continue;
        DATA32 color=alpha<<24;
        for (int shift=0;shift<24;shift+=8)
            color|=((255*((pixels[i]>>shift)&255)+alpha/2)/alpha)<<shift;
        pixels[i]=color;
    }
    imlib_image_put_back_data(pixels);
    char blend=imlib_context_get_blend();
    imlib_context_set_image(target);
    imlib_context_set_blend(1);
    imlib_blend_image_onto_image(glyphs,1,0,0,ink.width,ink.height,x+ink.x,y+ink.y,ink.width,ink.height);
    imlib_context_set_blend(blend);
    imlib_context_set_image(glyphs);
    imlib_free_image();
    imlib_context_set_image(target);
}

#else

// Keep the default backend on Imlib2 and its existing font cache.
text_font_t text_font_load(const char *spec) { return imlib_load_font(spec); }

void text_font_free(text_font_t font)
{
    imlib_context_set_font(font);
    imlib_free_font();
}

int text_font_height(text_font_t font)
{
    imlib_context_set_font(font);
    return imlib_get_maximum_font_ascent()-imlib_get_maximum_font_descent();
}

void text_size(text_font_t font, const char *text, int *width, int *height)
{
    imlib_context_set_font(font);
    imlib_get_text_size(text,width,height);
}

void text_draw(text_font_t font, int x, int y, const char *text)
{
    imlib_context_set_font(font);
    imlib_text_draw(x,y,text);
}

#endif
