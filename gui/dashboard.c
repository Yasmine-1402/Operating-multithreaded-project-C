#include "dashboard.h"
#include "experiments.h"

#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>

struct Dashboard {
    GtkWidget *window;
    GtkWidget *status_label;
    GtkWidget *generated_label;
    GtkWidget *completed_label;
    GtkWidget *rejected_label;
    GtkWidget *processing_label;
    GtkWidget *flow_label;
    GtkWidget *flight_bag_labels[3];
    GtkWidget *flight_bag_detail_labels[3];
    GtkWidget *monitor_label;
    GtkWidget *stats_label;
    GtkWidget *race_label;
    GtkWidget *deadlock_label;
    GtkWidget *contention_label;
    GtkSpinButton *baggage_entry;
    GtkSpinButton *arrival_entry;
    GtkSpinButton *sorting_entry;
    GtkSpinButton *conveyor_entry;
    GtkSpinButton *security_count_entry;
    GtkSpinButton *sorting_count_entry;
    GtkSpinButton *conveyor_count_entry;
    GtkSpinButton *speed_entry;
    GtkSpinButton *stations_entry;
    GtkSpinButton *conveyor_stations_entry;
    GtkSpinButton *failure_entry;
    GtkSpinButton *contention_workers_entry;
    GtkSpinButton *contention_stations_entry;
    Simulation simulation;
};

static Dashboard *g_dashboard;

static void read_config(Dashboard *dashboard, SimulationConfig *config) {
    simulation_config_defaults(config);
    config->baggage_count = gtk_spin_button_get_value_as_int(dashboard->baggage_entry);
    config->arrival_capacity = gtk_spin_button_get_value_as_int(dashboard->arrival_entry);
    config->sorting_capacity = gtk_spin_button_get_value_as_int(dashboard->sorting_entry);
    config->conveyor_capacity = gtk_spin_button_get_value_as_int(dashboard->conveyor_entry);
    config->security_count = gtk_spin_button_get_value_as_int(dashboard->security_count_entry);
    config->sorting_count = gtk_spin_button_get_value_as_int(dashboard->sorting_count_entry);
    config->conveyor_count = gtk_spin_button_get_value_as_int(dashboard->conveyor_count_entry);
    config->processing_ms = gtk_spin_button_get_value_as_int(dashboard->speed_entry);
    config->security_stations = gtk_spin_button_get_value_as_int(dashboard->stations_entry);
    config->conveyor_stations = gtk_spin_button_get_value_as_int(dashboard->conveyor_stations_entry);
    config->inspection_failure_percent = gtk_spin_button_get_value_as_int(dashboard->failure_entry);
}

static void start_clicked(GtkButton *button, gpointer data) {
    (void)button;
    Dashboard *dashboard = data;
    SimulationState state = simulation_get_state(&dashboard->simulation);
    if (state == SIM_RUNNING || state == SIM_PAUSED || state == SIM_STOPPING) return;
    SimulationConfig config;
    read_config(dashboard, &config);
    if (state == SIM_IDLE) {
        simulation_start(&dashboard->simulation);
    } else if (state == SIM_TERMINATED) {
        simulation_reset(&dashboard->simulation);
        if (simulation_init(&dashboard->simulation, &config) == 0) {
            simulation_start(&dashboard->simulation);
        }
    }
}

static void pause_clicked(GtkButton *button, gpointer data) {
    (void)button;
    simulation_pause(&((Dashboard *)data)->simulation);
}

static void resume_clicked(GtkButton *button, gpointer data) {
    (void)button;
    simulation_resume(&((Dashboard *)data)->simulation);
}

static void stop_clicked(GtkButton *button, gpointer data) {
    (void)button;
    simulation_stop(&((Dashboard *)data)->simulation);
}

static void reset_clicked(GtkButton *button, gpointer data) {
    (void)button;
    Dashboard *dashboard = data;
    simulation_reset(&dashboard->simulation);
    SimulationConfig config;
    read_config(dashboard, &config);
    if (simulation_init(&dashboard->simulation, &config) != 0) {
        gtk_label_set_text(GTK_LABEL(dashboard->status_label), "Initialization failed");
    }
}

static GtkWidget *make_label(const char *text, gboolean heading) {
    GtkWidget *label = gtk_label_new(text);
    gtk_label_set_xalign(GTK_LABEL(label), 0.0);
    gtk_widget_set_margin_start(label, 10);
    gtk_widget_set_margin_end(label, 10);
    gtk_widget_set_margin_top(label, heading ? 10 : 4);
    gtk_widget_set_margin_bottom(label, heading ? 6 : 4);
    return label;
}

static GtkSpinButton *make_spin(GtkWidget *grid, const char *title, int column, int row,
                                int minimum, int maximum, int value) {
    GtkWidget *label = gtk_label_new(title);
    gtk_label_set_xalign(GTK_LABEL(label), 0.0);
    gtk_grid_attach(GTK_GRID(grid), label, column, row, 1, 1);
    GtkAdjustment *adjustment = gtk_adjustment_new(value, minimum, maximum, 1, 10, 0);
    GtkWidget *spin = gtk_spin_button_new(adjustment, 1, 0);
    gtk_grid_attach(GTK_GRID(grid), spin, column + 1, row, 1, 1);
    return GTK_SPIN_BUTTON(spin);
}

static GtkWidget *make_control_button(const char *label, GCallback callback, gpointer data) {
    GtkWidget *button = gtk_button_new_with_label(label);
    g_signal_connect(button, "clicked", callback, data);
    return button;
}

static GtkWidget *make_card(void) {
    GtkWidget *card = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_widget_set_margin_start(card, 12);
    gtk_widget_set_margin_end(card, 12);
    gtk_widget_set_margin_top(card, 12);
    gtk_widget_set_margin_bottom(card, 12);
    gtk_widget_add_css_class(card, "panel");
    return card;
}

static GtkWidget *make_metric_card(const char *title, GtkWidget **value_label) {
    GtkWidget *card = make_card();
    GtkWidget *title_label = gtk_label_new(title);
    gtk_widget_add_css_class(title_label, "metric-title");
    gtk_label_set_xalign(GTK_LABEL(title_label), 0.0);
    *value_label = gtk_label_new("0");
    gtk_widget_add_css_class(*value_label, "metric-value");
    gtk_label_set_xalign(GTK_LABEL(*value_label), 0.0);
    gtk_box_append(GTK_BOX(card), title_label);
    gtk_box_append(GTK_BOX(card), *value_label);
    return card;
}

static void append_bag_ids(char *text, size_t text_size, size_t *used,
                           BagStatus status, Simulation *simulation) {
    int found = 0;
    for (size_t i = 0; i < simulation->baggage_record_count; ++i) {
        if (simulation->bags[i].status != status) continue;
        if (*used >= text_size - 1) return;
        size_t remaining = text_size - *used;
        int written;
        if (!found) {
            written = snprintf(text + *used, remaining, "  Bags: ");
        } else {
            written = snprintf(text + *used, remaining, ", ");
        }
        if (written < 0 || (size_t)written >= remaining) {
            *used = text_size - 1;
            return;
        }
        *used += (size_t)written;
        if (*used >= text_size - 1) return;
        remaining = text_size - *used;
        written = snprintf(text + *used, remaining, "#%llu",
                           (unsigned long long)simulation->bags[i].baggage_id);
        if (written < 0 || (size_t)written >= remaining) {
            *used = text_size - 1;
            return;
        }
        *used += (size_t)written;
        found = 1;
    }
    if (!found) {
        if (*used < text_size - 1) {
            int written = snprintf(text + *used, text_size - *used,
                                   "  No active baggage");
            if (written > 0) *used += (size_t)written < text_size - *used
                                     ? (size_t)written : text_size - *used - 1;
        }
    }
    if (*used < text_size - 1) {
        int written = snprintf(text + *used, text_size - *used, "\n");
        if (written > 0) *used += (size_t)written;
    }
}

static void append_flow_text(char *text, size_t text_size, size_t *used,
                             const char *format, ...) {
    if (*used >= text_size - 1) return;
    va_list args;
    va_start(args, format);
    int written = vsnprintf(text + *used, text_size - *used, format, args);
    va_end(args);
    if (written < 0) return;
    if ((size_t)written >= text_size - *used) {
        *used = text_size - 1;
    } else {
        *used += (size_t)written;
    }
}

static gboolean update_dashboard(gpointer data) {
    Dashboard *dashboard = data;
    Statistics stats;
    size_t arrival;
    size_t sorting;
    size_t conveyor;
    simulation_snapshot(&dashboard->simulation, &stats, &arrival, &sorting, &conveyor);
    if (stats.completed + stats.rejected >= (uint64_t)dashboard->simulation.config.baggage_count &&
        dashboard->simulation.config.baggage_count > 0 &&
        simulation_get_state(&dashboard->simulation) == SIM_RUNNING) {
        simulation_stop(&dashboard->simulation);
    }

    const char *state_name;
    SimulationState state = simulation_get_state(&dashboard->simulation);
    switch (state) {
        case SIM_IDLE: state_name = "IDLE"; break;
        case SIM_RUNNING: state_name = "RUNNING"; break;
        case SIM_PAUSED: state_name = "PAUSED"; break;
        case SIM_STOPPING: state_name = "STOPPING"; break;
        default: state_name = "TERMINATED"; break;
    }
    char text[512];
    snprintf(text, sizeof(text), "Simulation status: %s", state_name);
    gtk_label_set_text(GTK_LABEL(dashboard->status_label), text);
    snprintf(text, sizeof(text), "%llu", (unsigned long long)stats.generated);
    gtk_label_set_text(GTK_LABEL(dashboard->generated_label), text);
    snprintf(text, sizeof(text), "%llu", (unsigned long long)stats.completed);
    gtk_label_set_text(GTK_LABEL(dashboard->completed_label), text);
    snprintf(text, sizeof(text), "%llu", (unsigned long long)stats.rejected);
    gtk_label_set_text(GTK_LABEL(dashboard->rejected_label), text);
    snprintf(text, sizeof(text), "%llu", (unsigned long long)stats.currently_processing);
    gtk_label_set_text(GTK_LABEL(dashboard->processing_label), text);

    char flow[4096];
    size_t used = 0;
    Simulation *flow_simulation = &dashboard->simulation;
    pthread_mutex_lock(&flow_simulation->baggage_mutex);
    append_flow_text(flow, sizeof(flow), &used,
                     "CHECK-IN  ->  SECURITY  ->  SORTING  ->  CONVEYOR  ->  FLIGHTS\n\n"
                     "ARRIVAL QUEUE  %zu / %d\n",
                     arrival, flow_simulation->config.arrival_capacity);
    append_bag_ids(flow, sizeof(flow), &used, BAG_WAITING_FOR_SECURITY, flow_simulation);
    append_flow_text(flow, sizeof(flow), &used, "\nSECURITY INSPECTION\n");
    append_bag_ids(flow, sizeof(flow), &used, BAG_UNDER_INSPECTION, flow_simulation);
    append_flow_text(flow, sizeof(flow), &used, "\nSORTING QUEUE  %zu / %d\n",
                     sorting, flow_simulation->config.sorting_capacity);
    append_bag_ids(flow, sizeof(flow), &used, BAG_WAITING_FOR_SORTING, flow_simulation);
    append_bag_ids(flow, sizeof(flow), &used, BAG_SORTING, flow_simulation);
    append_flow_text(flow, sizeof(flow), &used, "\nCONVEYOR QUEUE  %zu / %d\n",
                     conveyor, flow_simulation->config.conveyor_capacity);
    append_bag_ids(flow, sizeof(flow), &used, BAG_WAITING_FOR_TRANSPORT, flow_simulation);
    append_bag_ids(flow, sizeof(flow), &used, BAG_IN_TRANSIT, flow_simulation);
    GString *flight_text[3] = {
        g_string_new(""), g_string_new(""), g_string_new("")
    };
    unsigned int flight_counts[3] = {0, 0, 0};
    for (size_t i = 0; i < flow_simulation->baggage_record_count; ++i) {
        Baggage *bag = &flow_simulation->bags[i];
        if (bag->status == BAG_CREATED || bag->flight_id < FLIGHT_A ||
            bag->flight_id > FLIGHT_C) {
            continue;
        }
        unsigned int flight = (unsigned int)bag->flight_id;
        ++flight_counts[flight];
        g_string_append_printf(flight_text[flight], "#%llu    %s\n",
                               (unsigned long long)bag->baggage_id,
                               baggage_status_name(bag->status));
    }
    pthread_mutex_unlock(&flow_simulation->baggage_mutex);
    gtk_label_set_text(GTK_LABEL(dashboard->flow_label), flow);
    for (unsigned int flight = 0; flight < 3; ++flight) {
        if (flight_counts[flight] == 0) {
            g_string_append(flight_text[flight], "No bags assigned yet");
        }
        char flight_summary[64];
        snprintf(flight_summary, sizeof(flight_summary), "%u baggage item%s",
                 flight_counts[flight], flight_counts[flight] == 1 ? "" : "s");
        gtk_label_set_text(GTK_LABEL(dashboard->flight_bag_labels[flight]), flight_summary);
        gtk_label_set_text(GTK_LABEL(dashboard->flight_bag_detail_labels[flight]),
                           flight_text[flight]->str);
        g_string_free(flight_text[flight], TRUE);
    }

    char monitor[4096];
    monitor[0] = '\0';
    Simulation *simulation = &dashboard->simulation;
    pthread_mutex_lock(&simulation->baggage_mutex);
    for (int i = 0; i < simulation->config.producer_count; ++i) {
        WorkerInfo *worker = &simulation->producer_info[i];
        snprintf(monitor + strlen(monitor), sizeof(monitor) - strlen(monitor),
                 "%-14s Producer  %-12s  Bag %llu  %s\n",
                 worker->name, worker->status, (unsigned long long)worker->baggage_id, worker->activity);
    }
    for (int i = 0; i < simulation->config.security_count; ++i) {
        WorkerInfo *worker = &simulation->security_info[i];
        snprintf(monitor + strlen(monitor), sizeof(monitor) - strlen(monitor),
                 "%-14s Security  %-12s  Bag %llu  %s\n",
                 worker->name, worker->status, (unsigned long long)worker->baggage_id, worker->activity);
    }
    for (int i = 0; i < simulation->config.sorting_count; ++i) {
        WorkerInfo *worker = &simulation->sorting_info[i];
        snprintf(monitor + strlen(monitor), sizeof(monitor) - strlen(monitor),
                 "%-14s Sorting   %-12s  Bag %llu  %s\n",
                 worker->name, worker->status, (unsigned long long)worker->baggage_id, worker->activity);
    }
    for (int i = 0; i < simulation->config.conveyor_count; ++i) {
        WorkerInfo *worker = &simulation->conveyor_info[i];
        snprintf(monitor + strlen(monitor), sizeof(monitor) - strlen(monitor),
                 "%-14s Conveyor  %-12s  Bag %llu  %s\n",
                 worker->name, worker->status, (unsigned long long)worker->baggage_id, worker->activity);
    }
    pthread_mutex_unlock(&simulation->baggage_mutex);
    gtk_label_set_text(GTK_LABEL(dashboard->monitor_label), monitor);

    double inspection = stats.inspected_count
        ? stats.inspection_time_sum / stats.inspected_count : 0.0;
    double sorting_time = stats.sorted_count
        ? stats.sorting_time_sum / stats.sorted_count : 0.0;
    double transport = stats.transported_count
        ? stats.transport_time_sum / stats.transported_count : 0.0;
    double total = stats.completed + stats.rejected ? stats.total_time_sum / (stats.completed + stats.rejected) : 0.0;
    double elapsed = stats.elapsed_seconds;
    snprintf(text, sizeof(text),
             "Average inspection: %.3f s\n"
             "Average sorting: %.3f s\n"
             "Average transport: %.3f s\n"
             "Average total time: %.3f s\n"
             "Maximum queue size: %llu\n"
             "Overall throughput: %.2f bags/s",
             inspection, sorting_time, transport, total,
             (unsigned long long)stats.max_queue_size,
             elapsed > 0.0 ? (stats.completed + stats.rejected) / elapsed : 0.0);
    gtk_label_set_text(GTK_LABEL(dashboard->stats_label), text);
    return G_SOURCE_CONTINUE;
}

static void race_clicked(GtkButton *button, gpointer data) {
    (void)button;
    Dashboard *dashboard = data;
    RaceResult unsync = experiments_race_unsynchronized();
    RaceResult sync = experiments_race_synchronized();
    char text[512];
    snprintf(text, sizeof(text),
             "Expected counter: %ld\n"
             "Unsynchronized: %s, actual %ld, difference %ld, time %.3f ms\n"
             "Mutex synchronized: %s, actual %ld, difference %ld, time %.3f ms",
             unsync.expected,
             unsync.success ? "complete" : "thread error",
             unsync.actual, unsync.difference, unsync.execution_ms,
             sync.success && sync.actual == sync.expected ? "PASS" : "FAIL",
             sync.actual, sync.difference, sync.execution_ms);
    gtk_label_set_text(GTK_LABEL(dashboard->race_label), text);
}

static void deadlock_clicked(GtkButton *button, gpointer data) {
    (void)button;
    Dashboard *dashboard = data;
    DeadlockResult result = experiments_deadlock();
    char text[512];
    snprintf(text, sizeof(text),
             "Experiment: %s\nThread A: %s\nThread B: %s\nR1 held by: %s\n"
             "R2 held by: %s\nWaiting graph: %s\nCircular wait detected: %s",
             result.success ? "complete" : "failed",
             result.thread_a_status, result.thread_b_status, result.resource_1_owner,
             result.resource_2_owner, result.waiting_relationship,
             result.circular_wait_detected ? "YES" : "NO");
    gtk_label_set_text(GTK_LABEL(dashboard->deadlock_label), text);
}

static void contention_clicked(GtkButton *button, gpointer data) {
    (void)button;
    Dashboard *dashboard = data;
    int workers = gtk_spin_button_get_value_as_int(dashboard->contention_workers_entry);
    int stations = gtk_spin_button_get_value_as_int(dashboard->contention_stations_entry);
    ContentionResult security = experiments_security_contention(workers, stations);
    ContentionResult conveyor = experiments_conveyor_contention(workers, stations);
    char text[512];
    snprintf(text, sizeof(text),
             "Security: %s - %d workers, %d stations, %d using stations, %d waiting\n"
             "Conveyor: %s - %d workers, %d stations, %d using stations, %d waiting",
             security.success ? "PASS" : "FAIL",
             security.workers, security.stations, security.processing, security.waiting,
             conveyor.success ? "PASS" : "FAIL",
             conveyor.workers, conveyor.stations, conveyor.processing, conveyor.waiting);
    gtk_label_set_text(GTK_LABEL(dashboard->contention_label), text);
}

Dashboard *dashboard_create(GtkApplication *app) {
    Dashboard *dashboard = calloc(1, sizeof(*dashboard));
    g_dashboard = dashboard;
    SimulationConfig config;
    simulation_config_defaults(&config);
    if (simulation_init(&dashboard->simulation, &config) != 0) {
        return dashboard;
    }

    dashboard->window = gtk_application_window_new(app);
    gtk_window_set_title(GTK_WINDOW(dashboard->window), "Smart Airport Baggage Handling System");
    gtk_window_set_default_size(GTK_WINDOW(dashboard->window), 1180, 820);
    GtkCssProvider *css_provider = gtk_css_provider_new();
    gtk_css_provider_load_from_string(css_provider,
        "window { background: #eef2f5; }"
        "notebook header { background: #0b1f33; }"
        "notebook tab { color: #d8e2ea; padding: 9px 14px; }"
        "notebook tab:checked { background: #1f4e79; color: white; }"
        ".panel { background: white; border-radius: 10px; border: 1px solid #dce3e8; "
        "box-shadow: 0 2px 8px rgba(11,31,51,0.08); }"
        ".metric-title { color: #667788; font-size: 11px; font-weight: bold; }"
        ".metric-value { color: #0b1f33; font-size: 22px; font-weight: bold; }"
        ".status-running { color: #198754; font-weight: bold; }"
        ".status-paused { color: #b7791f; font-weight: bold; }"
        "button { border-radius: 6px; padding: 8px 12px; }");
    gtk_style_context_add_provider_for_display(
        gdk_display_get_default(), GTK_STYLE_PROVIDER(css_provider),
        GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    g_object_unref(css_provider);
    GtkWidget *notebook = gtk_notebook_new();
    gtk_notebook_set_scrollable(GTK_NOTEBOOK(notebook), TRUE);
    gtk_window_set_child(GTK_WINDOW(dashboard->window), notebook);

    GtkWidget *page1 = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    dashboard->status_label = make_label("Simulation status: IDLE", TRUE);
    gtk_box_append(GTK_BOX(page1), dashboard->status_label);
    GtkWidget *metrics = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_margin_start(metrics, 12);
    gtk_widget_set_margin_end(metrics, 12);
    gtk_widget_set_hexpand(metrics, TRUE);
    dashboard->generated_label = gtk_label_new("0");
    dashboard->completed_label = gtk_label_new("0");
    dashboard->rejected_label = gtk_label_new("0");
    dashboard->processing_label = gtk_label_new("0");
    gtk_widget_add_css_class(dashboard->generated_label, "metric-value");
    gtk_widget_add_css_class(dashboard->completed_label, "metric-value");
    gtk_widget_add_css_class(dashboard->rejected_label, "metric-value");
    gtk_widget_add_css_class(dashboard->processing_label, "metric-value");
    gtk_box_append(GTK_BOX(metrics), make_metric_card("GENERATED", &dashboard->generated_label));
    gtk_box_append(GTK_BOX(metrics), make_metric_card("COMPLETED", &dashboard->completed_label));
    gtk_box_append(GTK_BOX(metrics), make_metric_card("REJECTED", &dashboard->rejected_label));
    gtk_box_append(GTK_BOX(metrics), make_metric_card("PROCESSING", &dashboard->processing_label));
    gtk_box_append(GTK_BOX(page1), metrics);

    GtkWidget *controls = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_widget_set_margin_start(controls, 10);
    gtk_widget_set_margin_end(controls, 10);
    gtk_box_append(GTK_BOX(controls), make_control_button("Start", G_CALLBACK(start_clicked), dashboard));
    gtk_box_append(GTK_BOX(controls), make_control_button("Pause", G_CALLBACK(pause_clicked), dashboard));
    gtk_box_append(GTK_BOX(controls), make_control_button("Resume", G_CALLBACK(resume_clicked), dashboard));
    gtk_box_append(GTK_BOX(controls), make_control_button("Stop", G_CALLBACK(stop_clicked), dashboard));
    gtk_box_append(GTK_BOX(controls), make_control_button("Reset", G_CALLBACK(reset_clicked), dashboard));
    gtk_box_append(GTK_BOX(page1), controls);

    GtkWidget *grid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(grid), 6);
    gtk_grid_set_column_spacing(GTK_GRID(grid), 12);
    gtk_widget_set_margin_start(grid, 10);
    gtk_widget_set_margin_end(grid, 10);
    gtk_widget_set_margin_top(grid, 10);
    dashboard->baggage_entry = make_spin(grid, "Baggage count", 0, 0, 1, 1000, 50);
    dashboard->speed_entry = make_spin(grid, "Processing ms", 0, 1, 1, 5000, 100);
    dashboard->arrival_entry = make_spin(grid, "Arrival queue", 0, 2, 1, 100, 10);
    dashboard->sorting_entry = make_spin(grid, "Sorting queue", 0, 3, 1, 100, 10);
    dashboard->conveyor_entry = make_spin(grid, "Conveyor queue", 0, 4, 1, 100, 10);
    dashboard->security_count_entry = make_spin(grid, "Security workers", 2, 0, 1, 20, 2);
    dashboard->sorting_count_entry = make_spin(grid, "Sorting workers", 2, 1, 1, 20, 2);
    dashboard->conveyor_count_entry = make_spin(grid, "Conveyor workers", 2, 2, 1, 20, 2);
    dashboard->stations_entry = make_spin(grid, "Security stations", 2, 3, 1, 20, 2);
    dashboard->conveyor_stations_entry = make_spin(grid, "Conveyor stations", 2, 4, 1, 20, 2);
    dashboard->failure_entry = make_spin(grid, "Reject percent", 4, 0, 0, 100, 0);
    gtk_box_append(GTK_BOX(page1), grid);
    gtk_notebook_append_page(GTK_NOTEBOOK(notebook), page1, gtk_label_new("Simulation Dashboard"));

    dashboard->flow_label = make_label("Preparing live pipeline...", TRUE);
    gtk_label_set_wrap(GTK_LABEL(dashboard->flow_label), TRUE);
    gtk_label_set_selectable(GTK_LABEL(dashboard->flow_label), TRUE);
    gtk_widget_add_css_class(dashboard->flow_label, "panel");
    GtkWidget *page2 = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_box_append(GTK_BOX(page2), dashboard->flow_label);
    GtkWidget *flight_grid = gtk_grid_new();
    gtk_grid_set_column_spacing(GTK_GRID(flight_grid), 12);
    gtk_widget_set_margin_start(flight_grid, 12);
    gtk_widget_set_margin_end(flight_grid, 12);
    gtk_widget_set_margin_top(flight_grid, 8);
    gtk_widget_set_hexpand(flight_grid, TRUE);
    const char *flight_names[] = {"FLIGHT A", "FLIGHT B", "FLIGHT C"};
    for (unsigned int flight = 0; flight < 3; ++flight) {
        GtkWidget *card = make_card();
        GtkWidget *heading = gtk_label_new(flight_names[flight]);
        gtk_label_set_xalign(GTK_LABEL(heading), 0.0);
        gtk_widget_add_css_class(heading, "metric-title");
        dashboard->flight_bag_labels[flight] = gtk_label_new("0 baggage items");
        gtk_label_set_xalign(GTK_LABEL(dashboard->flight_bag_labels[flight]), 0.0);
        gtk_widget_add_css_class(dashboard->flight_bag_labels[flight], "metric-value");
        dashboard->flight_bag_detail_labels[flight] = gtk_label_new("No bags assigned yet");
        gtk_label_set_xalign(GTK_LABEL(dashboard->flight_bag_detail_labels[flight]), 0.0);
        gtk_label_set_yalign(GTK_LABEL(dashboard->flight_bag_detail_labels[flight]), 0.0);
        gtk_label_set_selectable(GTK_LABEL(dashboard->flight_bag_detail_labels[flight]), TRUE);
        gtk_label_set_wrap(GTK_LABEL(dashboard->flight_bag_detail_labels[flight]), TRUE);
        GtkWidget *list_scroll = gtk_scrolled_window_new();
        gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(list_scroll),
                                       GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
        gtk_widget_set_size_request(list_scroll, 300, 240);
        gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(list_scroll),
                                      dashboard->flight_bag_detail_labels[flight]);
        gtk_box_append(GTK_BOX(card), heading);
        gtk_box_append(GTK_BOX(card), dashboard->flight_bag_labels[flight]);
        gtk_box_append(GTK_BOX(card), list_scroll);
        gtk_grid_attach(GTK_GRID(flight_grid), card, (int)flight, 0, 1, 1);
    }
    gtk_box_append(GTK_BOX(page2), flight_grid);
    gtk_notebook_append_page(GTK_NOTEBOOK(notebook), page2, gtk_label_new("Live Baggage Flow"));

    dashboard->monitor_label = make_label("Thread ID  Worker Type  Status  Baggage  Activity", TRUE);
    GtkWidget *page3 = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_box_append(GTK_BOX(page3), dashboard->monitor_label);
    gtk_notebook_append_page(GTK_NOTEBOOK(notebook), page3, gtk_label_new("Thread and Resources"));

    GtkWidget *page4 = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    dashboard->stats_label = make_label("Statistics", TRUE);
    gtk_box_append(GTK_BOX(page4), dashboard->stats_label);
    GtkWidget *race_button = make_control_button("Run Race Experiment", G_CALLBACK(race_clicked), dashboard);
    dashboard->race_label = make_label("Race result: not run", FALSE);
    gtk_box_append(GTK_BOX(page4), race_button);
    gtk_box_append(GTK_BOX(page4), dashboard->race_label);
    GtkWidget *deadlock_button = make_control_button("Run Deadlock Experiment", G_CALLBACK(deadlock_clicked), dashboard);
    dashboard->deadlock_label = make_label("Deadlock result: not run", FALSE);
    gtk_box_append(GTK_BOX(page4), deadlock_button);
    gtk_box_append(GTK_BOX(page4), dashboard->deadlock_label);
    GtkWidget *contention_grid = gtk_grid_new();
    gtk_widget_set_margin_start(contention_grid, 10);
    dashboard->contention_workers_entry = make_spin(contention_grid, "Workers", 0, 0, 1, 20, 4);
    dashboard->contention_stations_entry = make_spin(contention_grid, "Stations", 2, 0, 1, 20, 2);
    gtk_box_append(GTK_BOX(page4), contention_grid);
    GtkWidget *contention_button = make_control_button("Run Resource Contention", G_CALLBACK(contention_clicked), dashboard);
    dashboard->contention_label = make_label("Contention result: not run", FALSE);
    gtk_box_append(GTK_BOX(page4), contention_button);
    gtk_box_append(GTK_BOX(page4), dashboard->contention_label);
    gtk_notebook_append_page(GTK_NOTEBOOK(notebook), page4, gtk_label_new("Experiments and Analytics"));

    g_timeout_add(250, update_dashboard, dashboard);
    gtk_window_present(GTK_WINDOW(dashboard->window));
    return dashboard;
}

void dashboard_destroy(Dashboard *dashboard) {
    if (simulation_get_state(&dashboard->simulation) != SIM_IDLE) {
        simulation_reset(dashboard ? &dashboard->simulation : NULL);
    } else {
        simulation_destroy(&dashboard->simulation);
    }
    free(dashboard);
}
