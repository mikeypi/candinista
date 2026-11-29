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
#include "units.h"
#include "sensor.h"
#include "panel.h"
#include "yaml-loader.h"
#include "yaml-printer.h"
#include "gtk-glue.h"
#include "datalogging.h"

Configuration *cfg;

/*
 * Called when there is can data ready to be read. Read it from the frame, interpolate and convert if required
 * and update the corresponding display widgets.
 */
static int
process_can_frame (struct can_frame* frame)
{
    /*
     * 1) CAN Data is ready and has been read
     * 2) Find each sensor group with matching CAN ID in turn
     * 3) for each matching sensor group, find the linked panel group and then
     * use that to find the current panel 4) for each sensor in the sensor
     * group, retrieve the corresponding CAN data and send to the current panel
     * 4a) have to make sure that ids match so that not all panels have to use
     *      all sensors
     * 4b) have to send multiplexing data (and can_id for some reason)
     */

    if (frame -> can_id & (CAN_RTR_FLAG | CAN_ERR_FLAG)) {
        FALSE;
    }

    uint32_t can_id;

    if (frame -> can_id & CAN_EFF_FLAG) {
        /* Extended frame */
        can_id = frame -> can_id & CAN_EFF_MASK;
    } else {
        /* Standard frame */
        can_id = frame -> can_id & CAN_SFF_MASK;
    }

    for (int i = 0; i < cfg -> sensor_count; i++) {

        Sensor *s = s = &cfg -> sensors[i];

        if (s >= cfg -> sensors + cfg -> sensor_count) {
            s = cfg -> sensors;
        }

        if (((unsigned int) s -> can_id  & CAN_SFF_MASK) != (can_id & CAN_SFF_MASK)) {
            s++;
            continue;
        }

        if (s -> multiplexed) {
            int m = s -> multiplexer_offset;
            
            if (m < 0 || m >= frame -> len) {
                continue;
            }

            if (frame -> data[m] != s -> multiplexer_value) {
                continue;
            }
        }

        /* reaching here means that a sensor with matching CAN_ID has been located. */
        int offset = sensor_get_can_data_offset (s);
        int width = sensor_get_can_data_width(s);

        if (offset < 0 || width < 1 || width > 4 || offset + width > CAN_MAX_DLEN || offset + width > frame -> len) {
            fprintf(
                stderr,
                "Unsupported CAN BUS field width %d or offset %d for CAN ID %x\n",
                width, offset, s -> can_id);
            s++;
            continue;
        }
    
        uint32_t x = 0;

        if (!s -> little_endian) {
            for (int i = 0; i < width; i++) {
                x = (x << 8) | frame -> data[offset + i];
            }
        } else {
            for (int i = 0; i < width; i++) {
                x |= (uint32_t) frame -> data[offset + i] << (8 * i);
            }
        }

       /* Convert to signed or unsigned engineering value. */

        double value = (double) x;

        if (s -> is_signed) {
            int bits = width * 8;

            if (x & (UINT32_C(1) << (bits - 1))) {
                value -= (double) (UINT64_C(1) << bits);
            }
        }

        if (0 != sensor_get_n_values (s)) {
            /* apply interpolation */
            value = linear_interpolate (value,
                                        sensor_get_x_values (s),
                                        sensor_get_y_values (s),
                                        sensor_get_n_values (s));
        }

        double scale = sensor_get_scale (s);
        if (0 != scale) {
            value *= scale;
        }

        value += sensor_get_offset (s);
        register_write (s -> data_register_id, value);
        s++;
    }

    return TRUE;
}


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

            int ret = poll(fds, 2, 2000);
              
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
                    process_can_frame(&frame);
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


Panel**
activate_next_panel (Panel** p)
{

    Panel** q = p + 1;
        
    while (q < cfg -> panels + cfg -> panel_count) {
        if (((*p) -> row_index == (*q) -> row_index)
            && ((*p) -> column_index == (*q) -> column_index)) {
            break;
        }
        
        q++;
    }

    if (q == (cfg -> panels + cfg -> panel_count)) {
        q = cfg -> panels;
        while (q <= p) {
            if (((*p) -> row_index == (*q) -> row_index)
                && ((*p) -> column_index == (*q) -> column_index)) {
                break;
            }
        
            q++;
        }
    }

    (*p) -> visible = 0;
    (*q) -> visible = 1;
    
    return (q);
}

/*
 * clicking a panel is supposed to cycle through all of the panels that have the same x, and
 * y but different z coordinates.
 */
static void
on_pressed(GtkGestureClick* gesture,
           int              n_press,
           double           x,
           double           y,
           gpointer         caller_data)
{
    (void) gesture;
    (void) n_press;
    (void) x;
    (void) y;
  
    typedef struct {
        GtkDrawingArea* drawing_area;
        Panel** caller_panel;
        int timeout_id;
    } caller_data_struct;

    caller_data_struct* ctx = (caller_data_struct*) caller_data;
    Panel** p = ctx -> caller_panel;

    p = activate_next_panel (p);
    
    if (NULL != p) {
        ctx -> caller_panel = p;

        gtk_drawing_area_set_draw_func(ctx -> drawing_area, (*p) -> vtable -> draw, p, NULL);

        gtk_widget_queue_draw(GTK_WIDGET(ctx -> drawing_area));
        
        int timeout = panel_get_timeout ((*p));
        g_source_remove (ctx -> timeout_id);
        ctx -> timeout_id =
            g_timeout_add((0 == timeout) ? DEFAULT_TIMEOUT : timeout,
                          gtk_update_panel_value, ctx);
    }
}


static void
on_drawing_area_destroy (GtkWidget *widget, gpointer user_data)
{
    (void) widget;
  
    struct {
        GtkDrawingArea* drawing_area;
        Panel* cg;
        int timeout_id;
    }* ctx = user_data;

    if (0 != ctx -> timeout_id) {
        g_source_remove (ctx -> timeout_id);
    }

    g_free (ctx);
}


/*
 * Build the GTK GUI and associate the output widgets with the appropriate data struture so that their values
 * can be updated dynamically.
 */
static void
activate (GtkApplication* app,
          gpointer        user_data) {

    (void) user_data;
    GtkWidget* window;

    window = gtk_window_new ();
    g_return_if_fail (GTK_IS_WIDGET (window));

    gtk_window_set_default_size(GTK_WINDOW(window), 1024, 600);
    gtk_window_set_application (GTK_WINDOW (window), app);

    if (0 == remote_display) {
        gtk_window_fullscreen (GTK_WINDOW(window));
    }

    GtkGrid *grid = GTK_GRID(gtk_grid_new());
    g_return_if_fail (GTK_IS_WIDGET (grid));

    gtk_window_set_child (GTK_WINDOW (window), GTK_WIDGET(grid));
    gtk_grid_set_column_homogeneous (grid, TRUE);

    Panel** p = cfg -> panels;

    while (p < cfg -> panels + cfg -> panel_count) {
        if (0 == (*p) -> visible) {
            p++;
            continue;
        }
        
        GtkDrawingArea* drawing_area = GTK_DRAWING_AREA(gtk_drawing_area_new());
        gtk_widget_set_hexpand (GTK_WIDGET(drawing_area), TRUE);
        gtk_widget_set_vexpand (GTK_WIDGET(drawing_area), TRUE);

        assert (NULL != p);
	
        struct {
            GtkDrawingArea* drawing_area;
            Panel** cg;
            int timeout_id;
        }* ctx = g_new0 (typeof (*ctx), 1);

        guint timeout = panel_get_timeout (*p);

        ctx -> drawing_area = drawing_area;
        ctx -> cg = p;
        ctx -> timeout_id = g_timeout_add_full (G_PRIORITY_DEFAULT,
                                                (timeout == 0) ? 600 : timeout,
                                                gtk_update_panel_value,
                                                ctx,
                                                NULL);

        g_signal_connect (drawing_area, "destroy",
                          G_CALLBACK (on_drawing_area_destroy), ctx);

        gtk_drawing_area_set_draw_func (drawing_area, (*p) -> vtable -> draw, p, NULL);
      
        GtkGesture* click = gtk_gesture_click_new();
        g_signal_connect (click, "pressed",
                          G_CALLBACK (on_pressed), ctx);

        gtk_widget_add_controller (GTK_WIDGET (drawing_area), GTK_EVENT_CONTROLLER (click));
        gtk_grid_attach(grid, GTK_WIDGET(drawing_area), (*p) -> column_index,
                        (*p) -> row_index, 1, 1);

        p++;
    }

    gtk_window_present(GTK_WINDOW(window));
}

int
main (int argc, char** argv) {
    GtkApplication *app;
    GIOChannel* input_channel;
    int status;
    int option;

    (void) input_channel;
    
    get_environment_variables ();

    if (NULL == (cfg = configuration_load_yaml (config_file_name))) {
        fprintf (stderr, "unable to parse config file %s\n", config_file_name);
        exit (-1);
    }
  
    cfg_build_tables (cfg);

    while (-1 != (option = getopt (argc, argv, "dgpr"))) {
        switch (option) {
        case 'd':
            data_logging = 1;
            break;
      
        case 'p':
            configuration_print (stdout, cfg);
            exit (0);
            break;

        default:
            fprintf (stderr,
                     "Usage: %s options device_name.\n"
                     "Options:\n"
                     "\t -d: enable datalogging\n"
                     "\t -p: print yaml database\n"
                     "\t -r: print raw sensor values\n", argv[0]);

            exit (-1);
        }
    }


    app = gtk_application_new("org.gtk.example",
                              G_APPLICATION_NON_UNIQUE);

    g_signal_connect(app, "activate", G_CALLBACK(activate), NULL);

    int shutdown_pipe[2];

    if (pipe(shutdown_pipe) == -1) {
        perror("pipe");
        exit(EXIT_FAILURE);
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

    cfg_free(cfg);

    return status;
}
