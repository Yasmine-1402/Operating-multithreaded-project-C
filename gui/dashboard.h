#ifndef DASHBOARD_H
#define DASHBOARD_H

#include <gtk/gtk.h>
#include "simulation.h"

typedef struct Dashboard Dashboard;

Dashboard *dashboard_create(GtkApplication *app);
void dashboard_destroy(Dashboard *dashboard);

#endif
