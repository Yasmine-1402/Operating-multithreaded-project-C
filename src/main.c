#include "dashboard.h"

static void activate(GtkApplication *app, gpointer data) {
    (void)data;
    dashboard_create(app);
}

int main(int argc, char **argv) {
    GtkApplication *app = gtk_application_new(
        "com.carma.airportbaggage",
        G_APPLICATION_NON_UNIQUE);
    g_signal_connect(app, "activate", G_CALLBACK(activate), NULL);
    int status = g_application_run(G_APPLICATION(app), argc, argv);
    g_object_unref(app);
    return status;
}
