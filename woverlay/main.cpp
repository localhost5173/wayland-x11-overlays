#include <wayland-client.h>
#include <wayland-egl.h>
#include <EGL/egl.h>
#include <GL/gl.h>
#include <linux/input.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/mman.h>
#include <poll.h>
#include <chrono>
#include <iostream>
#include <sstream>
#include <iomanip>

// XDG Shell protocol (you'll need the generated headers)
#include "xdg-shell-client-protocol.h"
#include "wlr-layer-shell-unstable-v1-client-protocol.h"

using namespace std;

struct wayland_state {
    struct wl_display *display;
    struct wl_registry *registry;
    struct wl_compositor *compositor;
    struct wl_shm *shm;
    struct xdg_wm_base *xdg_wm_base;
    struct zwlr_layer_shell_v1 *layer_shell;
    
    struct wl_surface *surface;
    struct zwlr_layer_surface_v1 *layer_surface;
    struct wl_buffer *buffer;
    
    uint32_t *shm_data;
    int width, height;
    bool running;
};

// Timer variables
std::chrono::high_resolution_clock::time_point timer_start = std::chrono::high_resolution_clock::now();
const int COUNTDOWN_SECONDS = 600; // 10 minutes
int remaining_seconds = COUNTDOWN_SECONDS;

// Colors (ARGB format)
const uint32_t COLOR_BACKGROUND = 0x00000000;  // Fully transparent
const uint32_t COLOR_GREEN = 0xFF00FF00;
const uint32_t COLOR_ORANGE = 0xFFFFA500;
const uint32_t COLOR_RED = 0xFFFF0000;
const uint32_t COLOR_WHITE = 0xFFFFFFFF;

// Simple bitmap font data (8x8 characters)
static uint8_t font_8x8[][8] = {
    // '0'
    {0x3C, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x3C},
    // '1' 
    {0x18, 0x38, 0x18, 0x18, 0x18, 0x18, 0x18, 0x7E},
    // '2'
    {0x3C, 0x66, 0x06, 0x0C, 0x18, 0x30, 0x60, 0x7E},
    // '3'
    {0x3C, 0x66, 0x06, 0x1C, 0x06, 0x06, 0x66, 0x3C},
    // '4'
    {0x0C, 0x1C, 0x3C, 0x6C, 0x6C, 0x7E, 0x0C, 0x0C},
    // '5'
    {0x7E, 0x60, 0x60, 0x7C, 0x06, 0x06, 0x66, 0x3C},
    // '6'
    {0x1C, 0x30, 0x60, 0x7C, 0x66, 0x66, 0x66, 0x3C},
    // '7'
    {0x7E, 0x06, 0x0C, 0x18, 0x30, 0x30, 0x30, 0x30},
    // '8'
    {0x3C, 0x66, 0x66, 0x3C, 0x66, 0x66, 0x66, 0x3C},
    // '9'
    {0x3C, 0x66, 0x66, 0x66, 0x3E, 0x06, 0x0C, 0x38},
    // ':'
    {0x00, 0x00, 0x18, 0x18, 0x00, 0x18, 0x18, 0x00},
};

static int get_char_index(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c == ':') return 10;
    return -1;
}

static void draw_char(uint32_t *buffer, int buf_width, int buf_height, int x, int y, char c, uint32_t color, int scale = 3) {
    int idx = get_char_index(c);
    if (idx < 0) return;
    
    for (int row = 0; row < 8; row++) {
        uint8_t line = font_8x8[idx][row];
        for (int col = 0; col < 8; col++) {
            if (line & (0x80 >> col)) {
                // Draw scaled pixel with anti-aliasing effect
                for (int sy = 0; sy < scale; sy++) {
                    for (int sx = 0; sx < scale; sx++) {
                        int px = x + col * scale + sx;
                        int py = y + row * scale + sy;
                        if (px >= 0 && px < buf_width && py >= 0 && py < buf_height) {
                            buffer[py * buf_width + px] = color;
                        }
                    }
                }
                
                // Add subtle shadow/boldness effect
                for (int sy = 0; sy < scale; sy++) {
                    for (int sx = 0; sx < scale; sx++) {
                        int px = x + col * scale + sx + 1; // Offset by 1 pixel
                        int py = y + row * scale + sy + 1;
                        if (px >= 0 && px < buf_width && py >= 0 && py < buf_height) {
                            // Draw shadow with reduced opacity (darker version of background)
                            uint32_t shadow_color = 0x80000000; // Semi-transparent black
                            if (buffer[py * buf_width + px] == COLOR_BACKGROUND) {
                                buffer[py * buf_width + px] = shadow_color;
                            }
                        }
                    }
                }
            }
        }
    }
}

static void draw_text(uint32_t *buffer, int buf_width, int buf_height, 
                     const char *text, int x, int y, uint32_t color, int scale = 3) {
    int len = strlen(text);
    
    for (int i = 0; i < len; i++) {
        draw_char(buffer, buf_width, buf_height,
                 x + i * 8 * scale, y, text[i], color, scale);
    }
}

static string formatTime(int total_seconds) {
    if (total_seconds <= 0) {
        return "00:00";
    }
    
    int minutes = total_seconds / 60;
    int seconds = total_seconds % 60;
    
    std::stringstream ss;
    ss << std::setfill('0') << std::setw(2) << minutes << ":" 
       << std::setfill('0') << std::setw(2) << seconds;
    
    return ss.str();
}

static void draw_frame(struct wayland_state *state) {
    // Update timer
    auto now = std::chrono::high_resolution_clock::now();
    auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(now - timer_start).count();
    remaining_seconds = COUNTDOWN_SECONDS - elapsed;
    
    // Print timer updates to console every second
    static int last_printed_seconds = -1;
    if (remaining_seconds != last_printed_seconds) {
        last_printed_seconds = remaining_seconds;
        if (remaining_seconds > 0) {
            cout << "\rTimer: " << formatTime(remaining_seconds) << " remaining" << flush;
        } else {
            cout << "\rTIME UP!" << endl;
        }
    }
    
    string timer_string;
    if (remaining_seconds <= 0) {
        remaining_seconds = 0;
        timer_string = "TIME UP";
    } else {
        timer_string = formatTime(remaining_seconds);
    }

    // Clear buffer with background color
    for (int i = 0; i < state->width * state->height; i++) {
        state->shm_data[i] = COLOR_BACKGROUND;
    }

    // Choose text color based on remaining time
    uint32_t text_color;
    if (remaining_seconds <= 0) {
        text_color = COLOR_RED;
    } else if (remaining_seconds <= 60) { // Last minute - red
        text_color = COLOR_RED;
    } else if (remaining_seconds <= 300) { // Last 5 minutes - orange
        text_color = COLOR_ORANGE;
    } else {
        text_color = COLOR_GREEN;
    }

    // Center the text (scale 3 now)
    int scale = 3;
    int text_width = timer_string.length() * 8 * scale;
    int text_height = 8 * scale;
    int text_x = (state->width - text_width) / 2;
    int text_y = (state->height - text_height) / 2;

    draw_text(state->shm_data, state->width, state->height, 
             timer_string.c_str(), text_x, text_y, text_color, scale);

    // Re-attach buffer to ensure Wayland sees the changes
    wl_surface_attach(state->surface, state->buffer, 0, 0);
    wl_surface_damage(state->surface, 0, 0, state->width, state->height);
    wl_surface_commit(state->surface);

    // Exit when timer reaches zero
    if (remaining_seconds <= 0) {
        static auto timeout_start = std::chrono::high_resolution_clock::now();
        auto timeout_elapsed = std::chrono::duration_cast<std::chrono::seconds>(now - timeout_start).count();
        if (timeout_elapsed >= 3) {
            state->running = false;
        }
    }
}

static struct wl_buffer *create_buffer(struct wayland_state *state) {
    int stride = state->width * 4;
    int size = stride * state->height;

    int fd = memfd_create("buffer", 0);
    ftruncate(fd, size);

    state->shm_data = (uint32_t*)mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);

    struct wl_shm_pool *pool = wl_shm_create_pool(state->shm, fd, size);
    struct wl_buffer *buffer = wl_shm_pool_create_buffer(pool, 0, state->width, state->height, stride, WL_SHM_FORMAT_ARGB8888);
    
    wl_shm_pool_destroy(pool);
    close(fd);

    return buffer;
}

// Layer surface callbacks
static void layer_surface_configure(void *data, struct zwlr_layer_surface_v1 *layer_surface,
                                   uint32_t serial, uint32_t width, uint32_t height) {
    struct wayland_state *state = (struct wayland_state*)data;
    zwlr_layer_surface_v1_ack_configure(layer_surface, serial);
    
    if (width != 0 && height != 0) {
        state->width = width;
        state->height = height;
        
        if (state->buffer) {
            wl_buffer_destroy(state->buffer);
        }
        state->buffer = create_buffer(state);
        wl_surface_attach(state->surface, state->buffer, 0, 0);
        wl_surface_commit(state->surface);
    }
}

static void layer_surface_closed(void *data, struct zwlr_layer_surface_v1 *layer_surface) {
    struct wayland_state *state = (struct wayland_state*)data;
    state->running = false;
}

static const struct zwlr_layer_surface_v1_listener layer_surface_listener = {
    .configure = layer_surface_configure,
    .closed = layer_surface_closed,
};

// XDG WM Base callback
static void xdg_wm_base_ping(void *data, struct xdg_wm_base *xdg_wm_base, uint32_t serial) {
    xdg_wm_base_pong(xdg_wm_base, serial);
}

static const struct xdg_wm_base_listener xdg_wm_base_listener = {
    .ping = xdg_wm_base_ping,
};

// Registry callbacks
static void registry_global(void *data, struct wl_registry *registry,
                          uint32_t id, const char *interface, uint32_t version) {
    struct wayland_state *state = (struct wayland_state*)data;

    if (strcmp(interface, wl_compositor_interface.name) == 0) {
        state->compositor = (struct wl_compositor*)wl_registry_bind(registry, id, &wl_compositor_interface, 4);
    } else if (strcmp(interface, wl_shm_interface.name) == 0) {
        state->shm = (struct wl_shm*)wl_registry_bind(registry, id, &wl_shm_interface, 1);
    } else if (strcmp(interface, xdg_wm_base_interface.name) == 0) {
        state->xdg_wm_base = (struct xdg_wm_base*)wl_registry_bind(registry, id, &xdg_wm_base_interface, 1);
        xdg_wm_base_add_listener(state->xdg_wm_base, &xdg_wm_base_listener, state);
    } else if (strcmp(interface, zwlr_layer_shell_v1_interface.name) == 0) {
        state->layer_shell = (struct zwlr_layer_shell_v1*)wl_registry_bind(registry, id, &zwlr_layer_shell_v1_interface, 1);
    }
}

static void registry_global_remove(void *data, struct wl_registry *registry, uint32_t id) {
    // Handle global removal if needed
}

static const struct wl_registry_listener registry_listener = {
    .global = registry_global,
    .global_remove = registry_global_remove,
};

int main() {
    struct wayland_state state = {};
    
    state.display = wl_display_connect(NULL);
    if (!state.display) {
        fprintf(stderr, "Failed to connect to Wayland display\n");
        return 1;
    }

    state.registry = wl_display_get_registry(state.display);
    wl_registry_add_listener(state.registry, &registry_listener, &state);
    
    wl_display_roundtrip(state.display);

    if (!state.compositor || !state.layer_shell) {
        fprintf(stderr, "Required Wayland protocols not available\n");
        return 1;
    }

    // Create surface
    state.surface = wl_compositor_create_surface(state.compositor);
    
    // Create layer surface (overlay)
    state.layer_surface = zwlr_layer_shell_v1_get_layer_surface(
        state.layer_shell, state.surface, NULL,
        ZWLR_LAYER_SHELL_V1_LAYER_OVERLAY, "countdown-timer");

    // Configure the layer surface (larger size for bigger font)
    zwlr_layer_surface_v1_set_size(state.layer_surface, 300, 80);
    zwlr_layer_surface_v1_set_anchor(state.layer_surface, 
        ZWLR_LAYER_SURFACE_V1_ANCHOR_TOP | ZWLR_LAYER_SURFACE_V1_ANCHOR_LEFT);
    zwlr_layer_surface_v1_set_margin(state.layer_surface, 50, 0, 0, 50); // 50px offset
    zwlr_layer_surface_v1_set_keyboard_interactivity(state.layer_surface, 0);
    
    // Make the surface click-through by setting an empty input region
    struct wl_region *empty_region = wl_compositor_create_region(state.compositor);
    wl_surface_set_input_region(state.surface, empty_region);
    wl_region_destroy(empty_region);
    
    zwlr_layer_surface_v1_add_listener(state.layer_surface, &layer_surface_listener, &state);
    
    state.width = 300;
    state.height = 80;
    state.running = true;

    wl_surface_commit(state.surface);
    wl_display_roundtrip(state.display);

    // Create initial buffer
    state.buffer = create_buffer(&state);
    wl_surface_attach(state.surface, state.buffer, 0, 0);

    cout << "Wayland timer started! Counting down from 10 minutes..." << endl;
    cout << "Timer will automatically exit when finished." << endl;
    
    // Draw initial frame
    draw_frame(&state);

    // Main loop
    while (state.running) {
        // Process Wayland events with a timeout to ensure we keep updating
        struct pollfd fds[1];
        fds[0].fd = wl_display_get_fd(state.display);
        fds[0].events = POLLIN;
        
        // Poll with 100ms timeout
        int ret = poll(fds, 1, 100);
        
        if (ret > 0) {
            // There are events to process
            if (wl_display_dispatch(state.display) == -1) {
                break;
            }
        } else if (ret == 0) {
            // Timeout - no events, but we still want to update the timer
            wl_display_dispatch_pending(state.display);
        } else {
            // Error
            break;
        }
        
        draw_frame(&state);
        wl_display_flush(state.display);
    }

    // Cleanup
    if (state.buffer) wl_buffer_destroy(state.buffer);
    if (state.shm_data) munmap(state.shm_data, state.width * state.height * 4);
    if (state.layer_surface) zwlr_layer_surface_v1_destroy(state.layer_surface);
    if (state.surface) wl_surface_destroy(state.surface);
    if (state.layer_shell) zwlr_layer_shell_v1_destroy(state.layer_shell);
    if (state.compositor) wl_compositor_destroy(state.compositor);
    if (state.registry) wl_registry_destroy(state.registry);
    wl_display_disconnect(state.display);

    return 0;
}