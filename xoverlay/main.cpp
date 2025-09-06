/* 
 * Copyright (c) 2020 ericek111 <erik.brocko@letemsvetemapplem.eu>.
 * 
 * This program is free software: you can redistribute it and/or modify  
 * it under the terms of the GNU General Public License as published by  
 * the Free Software Foundation, version 3.
 *
 * This program is distributed in the hope that it will be useful, but 
 * WITHOUT ANY WARRANTY; without even the implied warranty of 
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU 
 * General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License 
 * along with this program. If not, see <http://www.gnu.org/licenses/>.
 */

#include <iostream>
#include <stdlib.h>
#include <climits>
#include <chrono>
#include <X11/Xos.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/Xatom.h>
#include <X11/extensions/shape.h>
#include <X11/extensions/Xcomposite.h>
#include <X11/extensions/Xfixes.h>
#include <math.h>
#include <sstream>
#include <iomanip>

using namespace std;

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

// Shape bitmap data (placeholder - you can replace with actual shape data)
static unsigned char myshape_bits[] = {
   0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
   0xff, 0xff, 0xff, 0xff };
static unsigned int myshape_width = 32;
static unsigned int myshape_height = 4;

// Events for normal windows
#define BASIC_EVENT_MASK (StructureNotifyMask|ExposureMask|PropertyChangeMask|EnterWindowMask|LeaveWindowMask|KeyPressMask|KeyReleaseMask|KeymapStateMask)
#define NOT_PROPAGATE_MASK (KeyPressMask|KeyReleaseMask|ButtonPressMask|ButtonReleaseMask|PointerMotionMask|ButtonMotionMask)

using namespace std;

Display *g_display;
int      g_screen;
Window   g_win;
int      g_disp_width;
int      g_disp_height;
Pixmap   g_bitmap;
Colormap g_colormap;

XColor red;
XColor black;
XColor white;
XColor green;
XColor orange;

// Timer variables
std::chrono::high_resolution_clock::time_point timer_start = std::chrono::high_resolution_clock::now();
const int COUNTDOWN_SECONDS = 600; // 10 minutes = 600 seconds
int remaining_seconds = COUNTDOWN_SECONDS;
string timer_string = "";

int     shape_event_base;
int     shape_error_base;

// The window size and position
int WIDTH  = 300;
int HEIGHT = 80;
int OFFSET_X = 50;
int OFFSET_Y = 50;

long event_mask = (StructureNotifyMask|ExposureMask|PropertyChangeMask|EnterWindowMask|LeaveWindowMask|KeyRelease | ButtonPress|ButtonRelease|KeymapStateMask);

void allow_input_passthrough (Window w) {
    XserverRegion region = XFixesCreateRegion (g_display, NULL, 0);

    //XFixesSetWindowShapeRegion (g_display, w, ShapeBounding, 0, 0, 0);
    XFixesSetWindowShapeRegion (g_display, w, ShapeInput, 0, 0, region);

    XFixesDestroyRegion (g_display, region);
}

void list_fonts() {
    char **fontlist;
    int num_fonts;
    fontlist = XListFonts (g_display, "*", 1000, &num_fonts);
    for (int i = 0; i < num_fonts; ++i) {
        fprintf(stderr, "> %s\n", fontlist[i]);
    }
}

// Create a XColor from 3 byte tuple (0 - 255, 0 - 255, 0 - 255).
XColor createXColorFromRGB(short red, short green, short blue) {
    XColor color;

    // m_color.red = red * 65535 / 255;
    color.red = (red * 0xFFFF) / 0xFF;
    color.green = (green * 0xFFFF) / 0xFF;
    color.blue = (blue * 0xFFFF) / 0xFF;
    color.flags = DoRed | DoGreen | DoBlue;

    if (!XAllocColor(g_display, DefaultColormap(g_display, g_screen), &color)) {
        std::cerr << "createXColorFromRGB: Cannot create color" << endl;
        exit(-1);
    }
    return color;
}

// Create a XColor from 3 byte tuple (0 - 255, 0 - 255, 0 - 255).
XColor createXColorFromRGBA(short red, short green, short blue, short alpha) {
    XColor color;

    // m_color.red = red * 65535 / 255;
    color.red = (red * 0xFFFF) / 0xFF;
    color.green = (green * 0xFFFF) / 0xFF;
    color.blue = (blue * 0xFFFF) / 0xFF;
    color.flags = DoRed | DoGreen | DoBlue;

    if (!XAllocColor(g_display, DefaultColormap(g_display, g_screen), &color)) {
        std::cerr << "createXColorFromRGB: Cannot create color" << endl;
        exit(-1);
    }

    *(&color.pixel) = ((*(&color.pixel)) & 0x00ffffff) | (alpha << 24);
    return color;
}

// Draw a character using bitmap font
void draw_char(Display *display, Window window, GC gc, int x, int y, char c, XColor color, int scale = 3) {
    int idx = get_char_index(c);
    if (idx < 0) return;

    // Draw shadow first
    XSetForeground(display, gc, black.pixel);
    for (int row = 0; row < 8; row++) {
        uint8_t line = font_8x8[idx][row];
        for (int col = 0; col < 8; col++) {
            if (line & (0x80 >> col)) {
                XFillRectangle(display, window, gc, x + col * scale + 1, y + row * scale + 1, scale, scale);
            }
        }
    }

    // Draw foreground character
    XSetForeground(display, gc, color.pixel);
    for (int row = 0; row < 8; row++) {
        uint8_t line = font_8x8[idx][row];
        for (int col = 0; col < 8; col++) {
            if (line & (0x80 >> col)) {
                XFillRectangle(display, window, gc, x + col * scale, y + row * scale, scale, scale);
            }
        }
    }
}

// Draw text string using bitmap font
void draw_text(Display *display, Window window, GC gc, const char *text, int x, int y, XColor color, int scale = 3) {
    int len = strlen(text);
    
    for (int i = 0; i < len; i++) {
        draw_char(display, window, gc, x + i * 8 * scale, y, text[i], color, scale);
    }
}

// Create a window
void createShapedWindow() {

    // Find a 32-bit ARGB visual
    XVisualInfo vinfo;
    if (!XMatchVisualInfo(g_display, g_screen, 32, TrueColor, &vinfo)) {
        std::cerr << "No ARGB visual found!" << std::endl;
        exit(1);
    }
    g_colormap = XCreateColormap(g_display, DefaultRootWindow(g_display), vinfo.visual, AllocNone);

    XSetWindowAttributes attr;
    attr.colormap = g_colormap;
    attr.background_pixmap = None;
    attr.background_pixel = 0; // Fully transparent
    attr.border_pixel = 0;
    attr.win_gravity = NorthWestGravity;
    attr.bit_gravity = ForgetGravity;
    attr.save_under = 1;
    attr.event_mask = BASIC_EVENT_MASK;
    attr.do_not_propagate_mask = NOT_PROPAGATE_MASK;
    attr.override_redirect = 1;

    unsigned long mask = CWColormap | CWBorderPixel | CWBackPixel | CWEventMask | CWWinGravity | CWBitGravity | CWSaveUnder | CWDontPropagate | CWOverrideRedirect;

    Window root = DefaultRootWindow(g_display);
    g_win = XCreateWindow(g_display, root, OFFSET_X, OFFSET_Y, WIDTH, HEIGHT, 0, vinfo.depth, InputOutput, vinfo.visual, mask, &attr);

    // Set window type to _NET_WM_WINDOW_TYPE_TOOLTIP for overlay effect
    Atom window_type = XInternAtom(g_display, "_NET_WM_WINDOW_TYPE", False);
    Atom tooltip_type = XInternAtom(g_display, "_NET_WM_WINDOW_TYPE_TOOLTIP", False);
    XChangeProperty(g_display, g_win, window_type, XA_ATOM, 32, PropModeReplace, (unsigned char *)&tooltip_type, 1);

    // Set window opacity to fully transparent (compositor required)
    unsigned long opacity = 0xFFFFFFFF; // 100% opaque (for true transparency, compositor must support)
    Atom opacity_atom = XInternAtom(g_display, "_NET_WM_WINDOW_OPACITY", False);
    XChangeProperty(g_display, g_win, opacity_atom, XA_CARDINAL, 32, PropModeReplace, (unsigned char *)&opacity, 1);

    g_bitmap = XCreateBitmapFromData(g_display, root, (char *)myshape_bits, myshape_width, myshape_height);

    // Input shape only (passthrough)
    XShapeCombineMask(g_display, g_win, ShapeInput, 0, 0, None, ShapeSet);

    // Shape event
    #define SHAPE_MASK ShapeNotifyMask
    XShapeSelectInput(g_display, g_win, SHAPE_MASK);

    allow_input_passthrough(g_win);

    // Show the window
    XMapWindow(g_display, g_win);

    red = createXColorFromRGBA(255, 0, 0, 255);
    black = createXColorFromRGBA(0, 0, 0, 200);
    white = createXColorFromRGBA(255, 255, 255, 255);
    green = createXColorFromRGBA(0, 255, 0, 255);
    orange = createXColorFromRGBA(255, 165, 0, 255);
}

string formatTime(int total_seconds) {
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

// Draw on the shaped window.
void draw()
{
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

    GC gc;
    XGCValues gcv;
    
    gc = XCreateGC (g_display, g_win, 0, 0);

    // Clear the window (to its transparent background)
    XClearWindow(g_display, g_win);

    // Choose color based on remaining time
    XColor text_color;
    if (remaining_seconds <= 0) {
        text_color = red;
    } else if (remaining_seconds <= 60) { // Last minute - red
        text_color = red;
    } else if (remaining_seconds <= 300) { // Last 5 minutes - orange
        text_color = orange;
    } else {
        text_color = green;
    }

    // Center the text (scale 3)
    int scale = 3;
    int text_width = timer_string.length() * 8 * scale;
    int text_height = 8 * scale;
    int text_x = (WIDTH - text_width) / 2;
    int text_y = (HEIGHT - text_height) / 2;
    
    draw_text(g_display, g_win, gc, timer_string.c_str(), text_x, text_y, text_color, scale);

    XFreeGC(g_display, gc);
    
    // Exit when timer reaches zero
    if (remaining_seconds <= 0) {
        // Show "TIME UP!" for 3 seconds then exit
        static auto timeout_start = std::chrono::high_resolution_clock::now();
        auto timeout_elapsed = std::chrono::duration_cast<std::chrono::seconds>(now - timeout_start).count();
        if (timeout_elapsed >= 3) {
            exit(0);
        }
    }
}

void openDisplay() {
    g_display = XOpenDisplay(0);

    if (!g_display) {
        cerr << "Failed to open X display" << endl;
        exit(-1);
    }

    g_screen    = DefaultScreen(g_display);

    g_disp_width  = DisplayWidth(g_display, g_screen);
    g_disp_height = DisplayHeight(g_display, g_screen);

    // Has shape extions?
    if (!XShapeQueryExtension (g_display, &shape_event_base, &shape_error_base)) {
       cerr << "NO shape extension in your system !" << endl;
       exit (-1);
    }
}


int main() {
    openDisplay();

    createShapedWindow();

    XEvent xevt;
    XExposeEvent *eev;
    XConfigureEvent *cev;
    XKeyEvent *kev;

    cout << "X11 timer started! Counting down from 10 minutes..." << endl;
    cout << "Press any key to exit early." << endl;

    while (1)
    {
        // Check for events (non-blocking)
        while (XPending(g_display) > 0) {
            XNextEvent(g_display, &xevt);
            // Note!  Shaped window generates some special events
            // You got "shape_event_base" from XShapeQueryExtension(...)
            if (xevt.type == shape_event_base + ShapeNotify)
            {
                cout << "Got shape changed event" << endl;
                continue;
            }
            switch (xevt.type)
            {
            case Expose:
                if (xevt.xexpose.count != 0) continue;
                eev = &xevt.xexpose;
                break;
            case KeyPress:
                kev = &xevt.xkey;
                cout << "\nTimer stopped by user input." << endl;
                exit(0);
                break;
            case ConfigureNotify:
                cev = &xevt.xconfigure;
                break;
            }
        }

        draw();
        usleep(100000); // Update every 100ms for smoother countdown
    }

    return 0;
}