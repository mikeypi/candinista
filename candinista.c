/*
 * Copyright (c) 2024, Joseph Hollinger
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions are met:
 *
 * 1. Redistributions of source code must retain the above copyright notice, this
 * list of conditions and the following disclaimer.
 *
 * 2. Redistributions in binary form must reproduce the above copyright notice,
 * this list of conditions and the following disclaimer in the documentation
 * and/or other materials provided with the distribution.
 *
 * 3. Neither the name of the copyright holder nor the names of its
 * contributors may be used to endorse or promote products derived from
 * this software without specific prior written permission.

 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
 * AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
 * DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
 * SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER
 * CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY,
 * OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
 * OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */

#include <unistd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <assert.h>
#include <fcntl.h>
#include <time.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <linux/ioctl.h>
#include <sys/stat.h>
#include <linux/types.h>

#include <linux/can.h>
#include <linux/can/raw.h>
#include <net/if.h>

#include <fontconfig/fontconfig.h>

#include <gtk/gtk.h>
#include <glib/gstdio.h>

#include <sys/time.h>

#include "candinista.h"
#include "can-decode.h"
#include "panel.h"
#include "configuration.h"
#include "datalogging.h"

Configuration *cfg;

static int open_can_socket(void)
{
    struct sockaddr_can addr = {0};
    struct ifreq ifr = {0};

    if (strlen(can_socket_name) >= sizeof(ifr.ifr_name)) {
        g_warning("CAN interface name too long");
        return -1;
    }

    int s = socket(PF_CAN, SOCK_RAW, CAN_RAW);

    if (-1 == s) {
        perror("CAN socket");
        return -1;
    }

    strcpy(ifr.ifr_name, can_socket_name);

    if (ioctl(s, SIOCGIFINDEX, &ifr) == -1) {
        perror("CAN ioctl");
        close(s);
        return -1;
    }

    addr.can_family = AF_CAN;
    addr.can_ifindex = ifr.ifr_ifindex;

    if (bind(s, (struct sockaddr *)&addr, sizeof(addr)) == -1) {
        perror("CAN bind");
        close(s);
        return -1;
    }

    return s;
}

static gboolean can_thread_exited(gpointer user_data)
{
    (void) user_data;
    
    g_print("CAN reader thread has exited\n");

    // Update application state
    // Display an error message
    // Mark sensor registers as invalid

    return G_SOURCE_REMOVE;
}

static gpointer can_thread(gpointer user_data)
{
    int shutdown_fd = GPOINTER_TO_INT(user_data);
  

    int s = open_can_socket();

    struct pollfd fds[2] = {
        {.fd = s, .events = POLLIN},
        {.fd = shutdown_fd, .events = POLLIN}
    };

    if (s != -1) {
        while (1) {

            int ret = poll(fds, 2, -1);
              
            if (ret < 0) {
                if (errno == EINTR) {
                    continue;
                }
              
                break;
            }

            /* Shutdown requested? */
            if (fds[1].revents & POLLIN) {
                break;
            }

            /* CAN socket error? */
            if (fds[0].revents & (POLLERR | POLLHUP | POLLNVAL)) {
                break;
            }

            /* CAN message available? */
            if (fds[0].revents & POLLIN) {

                struct can_frame frame;
                ssize_t n = read(s, &frame, sizeof(frame));

                if (n == sizeof(frame)) {
                    if (data_logging && !(frame.can_id & (CAN_RTR_FLAG | CAN_ERR_FLAG)))
                        log_data(&frame);
                    can_process_frame(cfg, &frame);
                } else {
                    g_warning("Unexpected CAN frame size: %zd", n);
                }
            }
        }

        close(s);
    }

    g_idle_add(can_thread_exited, user_data);

    return NULL;
}


/* Panels are sorted by row, column and layer during configuration setup. */
static bool
same_panel_cell (const Panel* p, const Panel* q)
{
    return p -> row_index == q -> row_index &&
           p -> column_index == q -> column_index;
}

static Panel**
activate_next_panel (Panel** p)
{
    Panel** q = p + 1;

    if (q < cfg -> panels + cfg -> panel_count &&
        same_panel_cell (*p, *q)) {
        return q;
    }

    /* Wrap to the first layer in this cell. */
    q = p;
    while (q > cfg -> panels && same_panel_cell (*p, *(q - 1))) {
        q--;
    }

    return q;
}


typedef struct {
    GtkDrawingArea* drawing_area;
    Panel** caller_panel;
} PanelContext;

/*
 * clicking a panel is supposed to cycle through all of the panels that have the same x, and
 * y but different z coordinates.
 */
static void
on_pressed (GtkGestureClick* gesture,
            int n_press,
            double x,
            double y,
            gpointer caller_data)
{
    (void) gesture;
    (void) n_press;
    (void) x;
    (void) y;

    PanelContext* ctx = caller_data;

    Panel** p = activate_next_panel (
        ctx -> caller_panel);

    if (NULL != p) {
        ctx -> caller_panel = p;
        panel_update (*p);

        gtk_drawing_area_set_draw_func (
            ctx -> drawing_area,
            (*p) -> vtable -> draw,
            p,
            NULL);

        gtk_widget_queue_draw (
            GTK_WIDGET (ctx -> drawing_area));
    }
}


static gboolean tick_callback(GtkWidget *widget, GdkFrameClock *frame_clock,
                              gpointer user_data) {
    (void) frame_clock;
    (void)user_data;
  
    for (GtkWidget* child = gtk_widget_get_first_child (widget);
         NULL != child;
         child = gtk_widget_get_next_sibling (child)) {

        if (GTK_IS_DRAWING_AREA (child)) {
            PanelContext* ctx = g_object_get_data (G_OBJECT (child),
                                                  "panel-context");
            if (ctx && ctx -> caller_panel && *ctx -> caller_panel &&
                panel_update (*ctx -> caller_panel))
                gtk_widget_queue_draw (child);
        }
    }

    return G_SOURCE_CONTINUE;
}


/* Theme changes are confined to the GTK main thread. */
static gboolean
on_theme_key_pressed (GtkEventControllerKey* controller,
                      guint keyval,
                      guint keycode,
                      GdkModifierType state,
                      gpointer user_data)
{
    (void) controller;
    (void) keycode;

    GtkWidget* grid = GTK_WIDGET (user_data);
    DisplayTheme theme;

    if (state & (GDK_CONTROL_MASK | GDK_ALT_MASK | GDK_SUPER_MASK | GDK_SHIFT_MASK))
        return FALSE;

    switch (keyval) {
    case GDK_KEY_F1:
        theme = DISPLAY_CLASSIC;
        break;
    case GDK_KEY_F2:
        theme = DISPLAY_JAPANESE_VFD;
        break;
    case GDK_KEY_F3:
        theme = DISPLAY_ANALOG_1970S;
        break;
    case GDK_KEY_F4:
        switch (cfg -> theme) {
        case DISPLAY_CLASSIC:
            theme = DISPLAY_JAPANESE_VFD;
            break;
        case DISPLAY_JAPANESE_VFD:
            theme = DISPLAY_ANALOG_1970S;
            break;
        default:
            theme = DISPLAY_CLASSIC;
            break;
        }
        break;
    default:
        return FALSE;
    }

    if (theme == cfg -> theme)
        return TRUE;

    cfg -> theme = theme;

    /* Include hidden layers so panel rotation retains the selected theme. */
    for (int i = 0; i < cfg -> panel_count; i++)
        cfg -> panels[i] -> theme = theme;

    /* Redraw even if no sensor value has changed. */
    for (GtkWidget* child = gtk_widget_get_first_child (grid);
         child != NULL;
         child = gtk_widget_get_next_sibling (child)) {
        if (GTK_IS_DRAWING_AREA (child))
            gtk_widget_queue_draw (child);
    }

    return TRUE;
}


/*
 * Build the GTK GUI and associate the output widgets with the appropriate data struture so that their values
 * can be updated dynamically.
 */
static void
activate (GtkApplication* app,
          gpointer user_data)
{
    (void) user_data;

    GtkWidget* window = gtk_window_new ();

    g_return_if_fail (GTK_IS_WIDGET (window));

    gtk_window_set_default_size (GTK_WINDOW (window),
                                 1024, 600);

    gtk_window_set_application (GTK_WINDOW (window), app);

    if (0 == remote_display) {
        gtk_window_fullscreen (GTK_WINDOW (window));
    }

    GtkGrid* grid = GTK_GRID (gtk_grid_new ());

    gtk_window_set_child (GTK_WINDOW (window),
                          GTK_WIDGET (grid));

    gtk_grid_set_column_homogeneous (grid, TRUE);
    gtk_grid_set_row_homogeneous (grid, TRUE);

    Panel** p = cfg -> panels;

    while (p < cfg -> panels + cfg -> panel_count) {

        if (p > cfg -> panels && same_panel_cell (*p, *(p - 1))) {
            p++;
            continue;
        }

        GtkDrawingArea* drawing_area =
            GTK_DRAWING_AREA (gtk_drawing_area_new ());

        gtk_widget_set_hexpand (
            GTK_WIDGET (drawing_area), TRUE);

        gtk_widget_set_vexpand (
            GTK_WIDGET (drawing_area), TRUE);

        PanelContext* ctx = g_new0 (PanelContext, 1);

        ctx -> drawing_area = drawing_area;
        ctx -> caller_panel = p;

        g_object_set_data_full (
            G_OBJECT (drawing_area),
            "panel-context",
            ctx,
            g_free);

        panel_update (*p);
        gtk_drawing_area_set_draw_func (
            drawing_area,
            (*p) -> vtable -> draw,
            p,
            NULL);

        GtkGesture* click = gtk_gesture_click_new ();

        g_signal_connect (
            click, "pressed",
            G_CALLBACK (on_pressed), ctx);

        gtk_widget_add_controller (
            GTK_WIDGET (drawing_area),
            GTK_EVENT_CONTROLLER (click));

        gtk_grid_attach (
            grid,
            GTK_WIDGET (drawing_area),
            (*p) -> column_index,
            (*p) -> row_index,
            (*p) -> column_span,
            (*p) -> row_span);

        p++;
    }

    gtk_widget_add_tick_callback (
        GTK_WIDGET (grid),
        tick_callback,
        NULL,
        NULL);

    GtkEventController* keys = gtk_event_controller_key_new ();
    gtk_event_controller_set_propagation_phase (keys, GTK_PHASE_CAPTURE);
    g_signal_connect (keys, "key-pressed",
                      G_CALLBACK (on_theme_key_pressed), grid);
    gtk_widget_add_controller (window, keys);

    gtk_window_present (GTK_WINDOW (window));
}


int
main (int argc, char** argv) {
    GtkApplication *app;
    GIOChannel* input_channel;
    int status;
    int option;

    (void) input_channel;
    
    get_environment_variables ();

    if (NULL == (cfg = configuration_load (config_file_name))) {
        fprintf (stderr, "unable to parse config file %s\n", config_file_name);
        exit (-1);
    }
  
    configuration_build_tables (cfg);

    while (-1 != (option = getopt (argc, argv, "dDgpr"))) {
        switch (option) {
        case 'd':
            data_logging = 1;
            break;
      
        case 'D':
            data_logging = 1;
            logging_full_capture = true;
            break;

        case 'p': {
            int result = configuration_save(stdout, cfg) ? EXIT_SUCCESS : EXIT_FAILURE;
            configuration_free(cfg);
            return result;
        }

        default:
            fprintf (stderr,
                     "Usage: %s options device_name.\n"
                     "Options:\n"
                     "\t -d: enable datalogging\n"
                     "\t -D: enable unthrottled datalogging\n"
                     "\t -p: print yaml database\n"
                     "\t -r: print raw sensor values\n", argv[0]);

            configuration_free(cfg);
            return EXIT_FAILURE;
        }
    }


    app = gtk_application_new("org.gtk.example",
                              G_APPLICATION_NON_UNIQUE);

    g_signal_connect(app, "activate", G_CALLBACK(activate), NULL);

    int shutdown_pipe[2];

    if (pipe(shutdown_pipe) == -1) {
        perror("pipe");
        g_object_unref(app);
        configuration_free(cfg);
        return EXIT_FAILURE;
    }
    
    GThread *reader = g_thread_new("can-reader",
                                   can_thread,
                                   GINT_TO_POINTER(shutdown_pipe[0]));

    argv[1] = NULL;
    argc = 1;

    status = g_application_run(G_APPLICATION(app), argc, argv);

    /* Request CAN reader termination here. */
    write(shutdown_pipe[1], "XXX", 1);

    /* Wait for the CAN reader to terminate. */
    g_thread_join(reader);

    close(shutdown_pipe[0]);
    close(shutdown_pipe[1]);

    g_object_unref(app);

    configuration_free(cfg);

    return status;
}
