#ifndef DIFFCHECKER_PLATFORM_LINUX_GTK_UTIL_HPP
#define DIFFCHECKER_PLATFORM_LINUX_GTK_UTIL_HPP

#include <gtk/gtk.h>
#include <memory>

#include "app/canvas.hpp"

struct ObjectUnref {
    void operator()(const gpointer object) const {
        g_object_unref(object);
    }
};

// Owns one reference to a GObject.
template <class T>
using UniqueObject = std::unique_ptr<T, ObjectUnref>;

struct GlibFree {
    void operator()(const gpointer memory) const {
        g_free(memory);
    }
};

using UniqueString = std::unique_ptr<char, GlibFree>;

struct ErrorFree {
    void operator()(GError* const error) const {
        g_error_free(error);
    }
};

using UniqueError = std::unique_ptr<GError, ErrorFree>;

inline GdkRGBA toRgba(const Color color) {
    return {static_cast<float>(color.red) / 255.0F, static_cast<float>(color.green) / 255.0F,
        static_cast<float>(color.blue) / 255.0F, 1.0F};
}

// Connects a function to a signal. Its parameters must be the ones the signal documents, then `gpointer data`.
template <class Function>
void connect(const gpointer object, const char* const signal, Function* const function, const gpointer data) {
    g_signal_connect_data(object, signal, reinterpret_cast<GCallback>(function), data, nullptr, G_CONNECT_DEFAULT);
}

#endif // DIFFCHECKER_PLATFORM_LINUX_GTK_UTIL_HPP
