#include "platform/linux/linux_print.hpp"

#include <poppler.h>

#include <algorithm>
#include <cmath>
#include <string>

namespace swiftnote {

namespace {

struct LinuxPrintContext {
    PopplerDocument* doc = nullptr;
    int              page_count = 0;
};

void on_print_begin(GtkPrintOperation* op, GtkPrintContext* /*ctx*/, gpointer user_data) {
    auto* pc = static_cast<LinuxPrintContext*>(user_data);
    if (pc && pc->page_count > 0) {
        gtk_print_operation_set_n_pages(op, pc->page_count);
    }
}

void on_print_draw_page(GtkPrintOperation* /*op*/, GtkPrintContext* ctx, gint page_nr, gpointer user_data) {
    auto* pc = static_cast<LinuxPrintContext*>(user_data);
    if (!pc || !pc->doc || page_nr < 0 || page_nr >= pc->page_count) return;

    PopplerPage* page = poppler_document_get_page(pc->doc, page_nr);
    if (!page) return;

    double pw = 595.28;
    double ph = 841.89;
    poppler_page_get_size(page, &pw, &ph);
    if (pw < 1.0) pw = 595.28;
    if (ph < 1.0) ph = 841.89;

    const double ctx_w = std::max(1.0, gtk_print_context_get_width(ctx));
    const double ctx_h = std::max(1.0, gtk_print_context_get_height(ctx));
    const double scale = std::min(ctx_w / pw, ctx_h / ph);
    const double tx = (ctx_w - pw * scale) * 0.5;
    const double ty = (ctx_h - ph * scale) * 0.5;

    cairo_t* cr = gtk_print_context_get_cairo_context(ctx);
    if (cr) {
        cairo_save(cr);
        cairo_translate(cr, tx, ty);
        cairo_scale(cr, scale, scale);
        poppler_page_render_for_printing(page, cr);
        cairo_restore(cr);
    }
    g_object_unref(page);
}

} // namespace

bool print_linux_pdf_file(
    GtkWindow* parent,
    const std::string& pdf_path_utf8,
    const std::string& job_title_utf8
) {
    if (pdf_path_utf8.empty()) return false;

    GError* err = nullptr;
    gchar* uri = g_filename_to_uri(pdf_path_utf8.c_str(), nullptr, &err);
    if (!uri) {
        if (err) g_error_free(err);
        return false;
    }

    PopplerDocument* doc = poppler_document_new_from_file(uri, nullptr, &err);
    g_free(uri);
    if (!doc) {
        if (err) g_error_free(err);
        return false;
    }

    const int n_pages = poppler_document_get_n_pages(doc);
    if (n_pages <= 0) {
        g_object_unref(doc);
        return false;
    }

    LinuxPrintContext pc{doc, n_pages};
    GtkPrintOperation* op = gtk_print_operation_new();
    gtk_print_operation_set_job_name(op, job_title_utf8.empty() ? "Swift note S" : job_title_utf8.c_str());
    gtk_print_operation_set_n_pages(op, n_pages);
    gtk_print_operation_set_unit(op, GTK_UNIT_POINTS);
    gtk_print_operation_set_use_full_page(op, FALSE);
    gtk_print_operation_set_embed_page_setup(op, TRUE);

    g_signal_connect(op, "begin-print", G_CALLBACK(on_print_begin), &pc);
    g_signal_connect(op, "draw-page", G_CALLBACK(on_print_draw_page), &pc);

    GError* print_err = nullptr;
    const GtkPrintOperationResult res = gtk_print_operation_run(
        op,
        GTK_PRINT_OPERATION_ACTION_PRINT_DIALOG,
        parent,
        &print_err
    );
    if (print_err) {
        g_error_free(print_err);
    }

    g_object_unref(op);
    g_object_unref(doc);

    return res == GTK_PRINT_OPERATION_RESULT_APPLY || res == GTK_PRINT_OPERATION_RESULT_IN_PROGRESS;
}

} // namespace swiftnote
