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

static void   gimp_row_filter_drawable_active_toggled      (GimpRowFilter    *row,
                                                            gboolean          active);

static void   gimp_row_filter_drawable_drag_data_get       (GtkWidget        *widget,
                                                            GdkDragContext   *context,
                                                            GtkSelectionData *selection_data,
                                                            guint             info,
                                                            guint             time,
                                                            gpointer          data);
static void    gimp_row_filter_drawable_drag_data_received (GtkWidget        *widget,
                                                            GdkDragContext   *context,
                                                            gint              x,
                                                            gint              y,
                                                            GtkSelectionData *selection_data,
                                                            guint             info,
                                                            guint             time,
                                                            gpointer          data);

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
  gtk_drag_source_set (GTK_WIDGET (row), GDK_BUTTON1_MASK,
                       targets, 1, GDK_ACTION_COPY | GDK_ACTION_MOVE);

  g_signal_connect (GTK_WIDGET (row), "drag-data-get",
                    G_CALLBACK (gimp_row_filter_drawable_drag_data_get), row);

  gtk_drag_dest_set (GTK_WIDGET (row), GTK_DEST_DEFAULT_ALL, targets, 1,
                     GDK_ACTION_MOVE);

  g_signal_connect (GTK_WIDGET (row), "drag-data-received",
                    G_CALLBACK (gimp_row_filter_drawable_drag_data_received), NULL);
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

  row = GIMP_ROW (widget);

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

      gimp_drawable_swap_filters (drawable, GIMP_FILTER (first_filter),
                                  GIMP_FILTER (second_filter));

      gimp_image_flush (gimp_item_get_image (GIMP_ITEM (drawable)));
    }
}
