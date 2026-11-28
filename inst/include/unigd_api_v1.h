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

    // Result of the *_wait calls (unigd >= 0.2.0.9002).
    typedef int32_t UNIGD_CALL_STATUS;
    // Done.
#define UNIGD_CALL_OK 0
    // Failed (unknown plot or renderer, rendering failed, device closing).
#define UNIGD_CALL_FAILED 1
    // R's main thread did not start the call within the wait, so it was not
    // done. The client gets a state_change once R runs tasks again.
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

        // Members above: unigd 0.2.0. Members below: unigd >= 0.2.0.9002;
        // clients must require that version (DESCRIPTION Imports) before
        // using them. New members are only ever appended.

        // Render a plot. A re-render at a new size needs R's main thread: wait
        // at most wait_ms for it to start the call (a started call runs to
        // completion). If it does not start in time, *status is
        // UNIGD_CALL_BUSY and the handle holds the stored page at its stored
        // size (NULL if there is none).
        UNIGD_RENDER_HANDLE(*device_render_create_wait)
        (UNIGD_HANDLE, UNIGD_RENDERER_ID, UNIGD_PLOT_ID, unigd_render_args, unigd_render_access *,
         uint32_t wait_ms, UNIGD_CALL_STATUS *status);

        // Remove a plot from history. Waits at most wait_ms for R's main
        // thread to start the call.
        UNIGD_CALL_STATUS (*device_plots_remove_wait)(UNIGD_HANDLE, UNIGD_PLOT_ID, uint32_t wait_ms);

        // Clear plot history. Waits at most wait_ms for R's main thread to
        // start the call.
        UNIGD_CALL_STATUS (*device_plots_clear_wait)(UNIGD_HANDLE, uint32_t wait_ms);
    };

#ifdef __cplusplus
}
#endif

#endif // UNIGD_EXTERNAL_API_V1_H
