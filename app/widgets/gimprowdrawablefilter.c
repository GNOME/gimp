/* GIMP - The GNU Image Manipulation Program
 * Copyright (C) 1995 Spencer Kimball and Peter Mattis
 *
 * gimprowdrawablefilter.c
 * Copyright (C) 2025 Michael Natterer <mitch@gimp.org>
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#include "config.h"

#include <gegl.h>
#include <gtk/gtk.h>

#include "widgets-types.h"

#include "core/gimpdrawable.h"
#include "core/gimpdrawable-filters.h"
#include "core/gimpdrawablefilter.h"
#include "core/gimpimage.h"
#include "core/gimpimage-undo-push.h"

#include "gimprowdrawablefilter.h"


struct _GimpRowDrawableFilter
{
  GimpRowFilter  parent_instance;
};

static GtkTargetEntry targets[] = {
   { "GTK_LIST_BOX_ROW", GTK_TARGET_SAME_APP, 0 }
};

static void        gimp_row_filter_drawable_active_toggled      (GimpRowFilter    *row,
                                                                 gboolean          active);

static void        gimp_row_filter_drawable_drag_begin          (GtkWidget        *widget,
                                                                 GdkDragContext   *context,
                                                                 gpointer          data);
static void        gimp_row_filter_drawable_drag_data_get       (GtkWidget        *widget,
                                                                 GdkDragContext   *context,
                                                                 GtkSelectionData *selection_data,
                                                                 guint             info,
                                                                 guint             time,
                                                                 gpointer          data);
static void         gimp_row_filter_drawable_drag_data_received (GtkWidget        *widget,
                                                                 GdkDragContext   *context,
                                                                 gint              x,
                                                                 gint              y,
                                                                 GtkSelectionData *selection_data,
                                                                 guint             info,
                                                                 guint             time,
                                                                 gpointer          data);
static void        gimp_row_filter_drawable_drag_end            (GtkWidget        *widget,
                                                                 GdkDragContext   *context);

static GtkWidget * gimp_row_filter_drawable_create_preview      (GimpRow          *row,
                                                                 GtkWidget        *widget);


G_DEFINE_TYPE (GimpRowDrawableFilter,
               gimp_row_drawable_filter,
               GIMP_TYPE_ROW_FILTER)

#define parent_class gimp_row_drawable_filter_parent_class


static void
gimp_row_drawable_filter_class_init (GimpRowDrawableFilterClass *klass)
{
  GimpRowFilterClass *row_filter_class = GIMP_ROW_FILTER_CLASS (klass);

  row_filter_class->active_toggled = gimp_row_filter_drawable_active_toggled;
}

static void
gimp_row_drawable_filter_init (GimpRowDrawableFilter *row)
{
  gtk_drag_source_set (_gimp_row_get_event_box (GIMP_ROW (row)),
                       GDK_BUTTON1_MASK, targets, 1,
                       GDK_ACTION_COPY | GDK_ACTION_MOVE);

  g_signal_connect (_gimp_row_get_event_box (GIMP_ROW (row)), "drag-begin",
                    G_CALLBACK (gimp_row_filter_drawable_drag_begin), NULL);
  g_signal_connect (_gimp_row_get_event_box (GIMP_ROW (row)), "drag-data-get",
                    G_CALLBACK (gimp_row_filter_drawable_drag_data_get), row);
  g_signal_connect (_gimp_row_get_event_box (GIMP_ROW (row)), "drag-end",
                    G_CALLBACK (gimp_row_filter_drawable_drag_end), NULL);

  gtk_drag_dest_set (_gimp_row_get_event_box (GIMP_ROW (row)),
                     GTK_DEST_DEFAULT_ALL, targets, 1, GDK_ACTION_COPY);

  g_signal_connect (_gimp_row_get_event_box (GIMP_ROW (row)),
                    "drag-data-received",
                    G_CALLBACK (gimp_row_filter_drawable_drag_data_received),
                    NULL);
}

static void
gimp_row_filter_drawable_active_toggled (GimpRowFilter *rowfilter,
                                         gboolean       active)
{
  GimpRow            *row      = GIMP_ROW (rowfilter);
  GimpViewable       *viewable = gimp_row_get_viewable (row);
  GimpContext        *context;
  GimpDrawableFilter *filter;

  if (viewable)
    {
      filter  = GIMP_DRAWABLE_FILTER (viewable);
      context = gimp_row_get_context (row);
      gimp_image_undo_push_filter_visibility_compressible (filter, context);
    }

  GIMP_ROW_FILTER_CLASS (parent_class)->active_toggled (rowfilter, active);

  if (viewable)
    {
      GimpDrawable *drawable = gimp_drawable_filter_get_drawable (filter);

      gimp_drawable_update (drawable, 0, 0, -1, -1);
      gimp_image_flush (gimp_item_get_image (GIMP_ITEM (drawable)));
    }
}

static void
gimp_row_filter_drawable_drag_begin (GtkWidget      *widget,
                                     GdkDragContext *context,
                                     gpointer        data)
{
  GtkWidget *frame;
  GtkWidget *window;
  GtkWidget *icon_widget;
  GimpRow   *row;

  row = GIMP_ROW (gtk_widget_get_ancestor (widget, GTK_TYPE_LIST_BOX_ROW));

  icon_widget = gimp_row_filter_drawable_create_preview (row, widget);

  window = gtk_window_new (GTK_WINDOW_POPUP);
  gtk_window_set_type_hint (GTK_WINDOW (window), GDK_WINDOW_TYPE_HINT_DND);
  gtk_window_set_screen (GTK_WINDOW (window),
                         gtk_widget_get_screen (widget));

  gtk_widget_realize (window);

  frame = gtk_frame_new (NULL);
  gtk_frame_set_shadow_type (GTK_FRAME (frame), GTK_SHADOW_OUT);
  gtk_container_add (GTK_CONTAINER (window), frame);
  gtk_widget_set_visible (frame, TRUE);

  gtk_container_add (GTK_CONTAINER (frame), icon_widget);
  gtk_widget_set_visible (icon_widget, TRUE);

  g_object_set_data_full (G_OBJECT (widget), "gimp-dnd-data-widget",
                          window, (GDestroyNotify) gtk_widget_destroy);

#ifndef PLATFORM_OSX
  /* Gtk-WARNING: gtk_drag_set_icon_widget is not supported on Mac OS X */
  gtk_drag_set_icon_widget (context, window, -8, -8);
#endif

  /*  remember for which drag context the widget was made  */
  g_object_set_data (G_OBJECT (window), "gimp-gdk-drag-context", context);
}

static void
gimp_row_filter_drawable_drag_data_get (GtkWidget        *widget,
                                        GdkDragContext   *context,
                                        GtkSelectionData *selection_data,
                                        guint             info,
                                        guint             time,
                                        gpointer          data)
{
  gtk_selection_data_set (selection_data,
                          gdk_atom_intern_static_string ("GTK_LIST_BOX_ROW"),
                          32,
                          (const guchar *) &widget,
                          sizeof (gpointer));
}

static void
gimp_row_filter_drawable_drag_data_received (GtkWidget        *widget,
                                             GdkDragContext   *context,
                                             gint              x,
                                             gint              y,
                                             GtkSelectionData *selection_data,
                                             guint             info,
                                             guint             time,
                                             gpointer          data)
{
  GimpRow      *row;
  GimpRow      *dragged_row;
  GtkWidget    *source;
  GimpViewable *viewable;
  GimpViewable *dragged_viewable;

  row         = GIMP_ROW (gtk_widget_get_ancestor (widget, GTK_TYPE_LIST_BOX_ROW));
  source      = *(gpointer *) gtk_selection_data_get_data (selection_data);
  dragged_row = GIMP_ROW (gtk_widget_get_ancestor (source, GTK_TYPE_LIST_BOX_ROW));

  viewable         = gimp_row_get_viewable (row);
  dragged_viewable = gimp_row_get_viewable (dragged_row);

  if (viewable && dragged_viewable)
    {
      GimpDrawable       *drawable;
      GimpDrawableFilter *first_filter;
      GimpDrawableFilter *second_filter;

      first_filter  = GIMP_DRAWABLE_FILTER (viewable);
      second_filter = GIMP_DRAWABLE_FILTER (dragged_viewable);
      drawable      = gimp_drawable_filter_get_drawable (first_filter);

      if (first_filter != second_filter)
        {
          gimp_drawable_swap_filters (drawable, GIMP_FILTER (first_filter),
                                      GIMP_FILTER (second_filter));

          gimp_image_flush (gimp_item_get_image (GIMP_ITEM (drawable)));
        }
      else
        {
          gtk_drag_finish (context, FALSE, FALSE, time);
          return;
        }
    }
  gtk_drag_finish (context, TRUE, FALSE, time);
}

static void
gimp_row_filter_drawable_drag_end (GtkWidget      *widget,
                                   GdkDragContext *context)
{
  GtkWidget *icon_widget;

  icon_widget = g_object_get_data (G_OBJECT (widget), "gimp-dnd-data-widget");

  if (icon_widget)
    {
      /*  destroy the icon_widget only if it was made for this drag
       *  context. See bug #139337.
       */
      if (g_object_get_data (G_OBJECT (icon_widget),
                             "gimp-gdk-drag-context") ==
          (gpointer) context)
        {
          g_object_set_data (G_OBJECT (widget), "gimp-dnd-data-widget", NULL);
        }
    }
}

static GtkWidget *
gimp_row_filter_drawable_create_preview (GimpRow   *row,
                                         GtkWidget *widget)
{
  GimpDrawableFilter *filter;
  GimpViewable       *viewable;
  GtkWidget          *icon_widget = NULL;
  GtkWidget          *label;
  GtkWidget          *preview_label;
  GtkWidget          *icon;
  gchar              *icon_name = NULL;

  viewable = gimp_row_get_viewable (row);
  filter   = GIMP_DRAWABLE_FILTER (viewable);

  g_object_get (filter, "icon-name", &icon_name, NULL);

  label         = gtk_bin_get_child (GTK_BIN (widget));
  preview_label = gtk_label_new (gtk_label_get_text (GTK_LABEL (label)));
  icon          = gtk_image_new_from_icon_name (icon_name, GTK_ICON_SIZE_BUTTON);
  g_free (icon_name);

  icon_widget = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 6);
  gtk_box_pack_start (GTK_BOX (icon_widget), icon, FALSE, FALSE, 2);
  gtk_box_pack_start (GTK_BOX (icon_widget), preview_label, FALSE, FALSE, 2);

  gtk_widget_set_visible (icon, TRUE);
  gtk_widget_set_visible (preview_label, TRUE);

  return icon_widget;
}
