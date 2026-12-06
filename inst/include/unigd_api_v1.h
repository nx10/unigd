#ifndef UNIGD_EXTERNAL_API_V1_H
#define UNIGD_EXTERNAL_API_V1_H

#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

#include <stdbool.h>

    typedef void *UNIGD_HANDLE;
    typedef void *UNIGD_RENDER_HANDLE;
    typedef void *UNIGD_RENDERERS_HANDLE;
    typedef void *UNIGD_RENDERERS_ENTRY_HANDLE;
    typedef void *UNIGD_FIND_HANDLE;
    typedef const char *UNIGD_RENDERER_ID;
    typedef uint32_t UNIGD_PLOT_ID;
    typedef uint32_t UNIGD_PLOT_INDEX;
    typedef int32_t UNIGD_PLOT_RELATIVE;
    typedef uint32_t UNIGD_CLIENT_ID;

    struct unigd_graphics_client
    {
        void (*start)(void *);
        void (*close)(void *);
        void (*state_change)(void *);
        const char *(*info)(void *);
    };

    struct unigd_renderer_info
    {
        UNIGD_RENDERER_ID id;
        const char *mime;
        const char *fileext;
        const char *name;
        const char *type;
        const char *description;
        bool text;
    };

    struct unigd_renderers_list
    {
        const unigd_renderer_info *entries;
        uint64_t size;
    };

    struct unigd_device_state
    {
        int upid;
        UNIGD_PLOT_INDEX hsize;
        bool active;
    };

    struct unigd_render_args
    {
        double width;
        double height;
        double scale;
    };

    struct unigd_render_access
    {
        const uint8_t *buffer;
        uint64_t size;
    };

    struct unigd_find_results
    {
        unigd_device_state state;
        UNIGD_PLOT_INDEX size;
        UNIGD_PLOT_ID *ids;
    };

    // What a stored plot draws (API revision 2, unigd >= 0.2.0.9005), for
    // clients that pick an output format by cost. Counted when R draws, so
    // reading them is cheap. An estimate: the content of patterns, masks,
    // groups, clipping paths and stroked and filled paths counts once per
    // stream, but nested reuse and repeated clip paths may count again.
    // Members are only ever appended: the client sets size, and unigd fills
    // the members that fit in it.
    struct unigd_plot_stats
    {
        // In: sizeof(unigd_plot_stats) as the client knows it. Out: the bytes
        // unigd filled, at most that.
        uint64_t size;
        // Stored size of the plot, in the units of unigd_render_args.
        double width;
        double height;
        uint64_t draw_calls;
        uint64_t markers;       // circles
        uint64_t rects;
        uint64_t segments;      // lines
        uint64_t paths;         // polylines, polygons, paths, stroked and filled paths
        uint64_t vertices;      // points of polylines, polygons and paths
        uint64_t texts;
        uint64_t text_bytes;    // UTF-8
        uint64_t glyph_runs;
        uint64_t glyphs;
        uint64_t glyph_points;  // points of glyph outlines
        uint64_t rasters;
        uint64_t raster_pixels;
        uint64_t group_uses;
    };

    // Result of the *_wait calls (API revision 1, unigd >= 0.2.0.9002).
    typedef int32_t UNIGD_CALL_STATUS;
    // Done.
#define UNIGD_CALL_OK 0
    // Failed: unknown or missing plot, unknown renderer, rendering failed, or
    // the device is closing.
#define UNIGD_CALL_FAILED 1
    // R's main thread could not run the call within the wait, so it was not
    // done. The client gets a state_change (new upid) once R runs tasks again,
    // at the latest with the next drawing.
#define UNIGD_CALL_BUSY 2

    // unigd API access version 1
    struct unigd_api_v1
    {
        // GENERAL

        // Send a log message to R (thread safe).
        void (*log)(const char *t_message);

        // Info about unigd installation.
        const char *(*info)();

        // DEVICE
        
        // Get a new unused client ID.
        UNIGD_CLIENT_ID (*register_client_id)();

        // Attach a client to the unigd device.
        UNIGD_HANDLE(*device_attach)
        (int devnum, unigd_graphics_client *client, UNIGD_CLIENT_ID client_id, void *);

        // Get client.
        void *(*device_get)(int devnum, UNIGD_CLIENT_ID client_id);

        // Destroy device handle.
        void (*device_destroy)(UNIGD_HANDLE);

        // Get the current unigd device state.
        unigd_device_state (*device_state)(UNIGD_HANDLE);

        // RENDERING

        // Render a plot.
        UNIGD_RENDER_HANDLE(*device_render_create)
        (UNIGD_HANDLE, UNIGD_RENDERER_ID, UNIGD_PLOT_ID, unigd_render_args, unigd_render_access *);

        // Free render memory.
        void (*device_render_destroy)(UNIGD_RENDER_HANDLE);

        // HISTORY

        // Remove a plot from history.
        bool (*device_plots_remove)(UNIGD_HANDLE, UNIGD_PLOT_ID);

        // Clear plot history.
        bool (*device_plots_clear)(UNIGD_HANDLE);

        // Plot ID lookup.
        UNIGD_FIND_HANDLE(*device_plots_find)
        (UNIGD_HANDLE, UNIGD_PLOT_RELATIVE offset, UNIGD_PLOT_INDEX limit, unigd_find_results *results);

        // Free plot ID lookup memory.
        void (*device_plots_find_destroy)(UNIGD_FIND_HANDLE);

        // RENDERERS

        // Get full list of available renderers.
        UNIGD_RENDERERS_HANDLE(*renderers)
        (unigd_renderers_list *renderer);

        // Free memory of renderers list.
        void (*renderers_destroy)(UNIGD_RENDERERS_HANDLE);

        // Renderer ID lookup.
        UNIGD_RENDERERS_ENTRY_HANDLE(*renderers_find)
        (UNIGD_RENDERER_ID, unigd_renderer_info *renderer);

        // Free memory of renderer lookup.
        void (*renderers_find_destroy)(UNIGD_RENDERERS_ENTRY_HANDLE);

        // Members above: API revision 0 (unigd 0.2.0). Members below exist
        // only from the revision noted. The struct of an older unigd ends
        // before them: check unigd_api_v1_revision() (unigd_api.h) before
        // touching them. New members are only ever appended.

        // Revision 1 (unigd >= 0.2.0.9002). The calls without wait_ms above
        // wait for R's main thread indefinitely; these wait at most wait_ms
        // for it to start the call (a started call runs to completion). If R
        // could not run the call within the wait, the status is
        // UNIGD_CALL_BUSY, the queued request is skipped when R gets to it
        // and the client gets a state_change once R runs tasks again. A
        // wait_ms of 0 queues nothing: it reports UNIGD_CALL_BUSY right away
        // if R would be needed, and schedules no state_change.

        // Render a plot. A re-render at a new size needs R's main thread; a
        // replay whose plotting code errors renders what was drawn until
        // then. Status UNIGD_CALL_OK, but at the stored size: a plot with
        // nothing to replay (display list inhibited), and a plot that R is
        // drawing on (a replay would break the running code; the client gets
        // a state_change once the drawing has finished). A render with
        // wait_ms 0 right after tells: UNIGD_CALL_BUSY means the stored page
        // is not complete at the requested size. When busy (wait_ms > 0), the
        // handle holds the stored page at its stored size, or is NULL if
        // there is none. wait_ms bounds the wait for R to start the request;
        // a replay R has started and the render itself come on top.
        UNIGD_RENDER_HANDLE(*device_render_create_wait)
        (UNIGD_HANDLE, UNIGD_RENDERER_ID, UNIGD_PLOT_ID, unigd_render_args, unigd_render_access *,
         uint32_t wait_ms, UNIGD_CALL_STATUS *status);

        // Remove a plot from history.
        UNIGD_CALL_STATUS (*device_plots_remove_wait)(UNIGD_HANDLE, UNIGD_PLOT_ID, uint32_t wait_ms);

        // Clear plot history.
        UNIGD_CALL_STATUS (*device_plots_clear_wait)(UNIGD_HANDLE, uint32_t wait_ms);

        // Revision 2 (unigd >= 0.2.0.9005).

        // What a stored plot draws, as recorded (a plot R is drawing on counts
        // what it has drawn so far). Pass (UNIGD_PLOT_ID)-1 for the newest
        // plot. Never waits for R's main thread. Set stats->size first.
        // Returns false if the plot does not exist.
        bool (*device_plot_stats)(UNIGD_HANDLE, UNIGD_PLOT_ID, unigd_plot_stats *stats);
    };

#ifdef __cplusplus
}
#endif

#endif // UNIGD_EXTERNAL_API_V1_H
