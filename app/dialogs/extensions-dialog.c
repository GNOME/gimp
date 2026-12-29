/* GIMP - The GNU Image Manipulation Program
 * Copyright (C) 1995-1997 Spencer Kimball and Peter Mattis
 *
 * extension-dialog.c
 * Copyright (C) 2018 Jehan <jehan@gimp.org>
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

#include <cairo-gobject.h>
#include <gegl.h>
#include <gtk/gtk.h>

#include "libgimpwidgets/gimpwidgets.h"

#include "dialogs-types.h"

#include "core/gimp.h"
#include "core/gimp-utils.h"
#include "core/gimpextensionmanager.h"
#include "core/gimpextension.h"

#include "widgets/gimpextensiondetails.h"
#include "widgets/gimpextensionlist.h"
#include "widgets/gimphelp-ids.h"
#include "widgets/gimpprefsbox.h"

#include "extensions-dialog.h"

#include "gimp-intl.h"

#define GIMP_EXTENSION_LIST_STACK_CHILD    "extension-list"
#define GIMP_EXTENSION_DETAILS_STACK_CHILD "extension-details"

static void extensions_dialog_response            (GtkWidget            *widget,
                                                   gint                  response_id,
                                                   GtkWidget            *dialog);
static void extensions_dialog_search_activate     (GtkEntry             *entry,
                                                   gpointer              user_data);
static void extensions_dialog_search_icon_pressed (GtkEntry             *entry,
                                                   GtkEntryIconPosition  icon_pos,
                                                   GdkEvent             *event,
                                                   gpointer              user_data);
static void extensions_dialog_extension_activated (GimpExtensionList    *list,
                                                   GimpExtension        *extension,
                                                   GtkStack             *stack);
static void extensions_dialog_back_button_clicked (GtkButton            *button,
                                                   GtkStack             *stack);

static void extensions_dialog_reset_bar           (GtkWidget            *dialog);
static void extensions_dialog_bar_response        (GtkInfoBar           *bar,
                                                   gint                  response_id,
                                                   GtkWidget            *dialog);
static void extensions_dialog_highlight_extension (GtkWidget            *dialog,
                                                   GimpExtension        *extension);


/*  Public functions  */

GtkWidget *
extensions_dialog_new (Gimp *gimp)
{
  GtkWidget   *dialog;
  GtkWidget   *bar;
  GtkWidget   *label;
  GtkWidget   *stack;
  GtkWidget   *stacked;
  GtkWidget   *vbox;
  GtkWidget   *hbox;
  GtkWidget   *list;
  GtkWidget   *widget;
  GtkTreeIter  top_iter;

  dialog = gimp_dialog_new (C_("GIMP extensions", "Extensions"), "gimp-extensions",
                            NULL, 0,
                            gimp_standard_help_func, GIMP_HELP_EXTENSIONS_DIALOG,
                            _("_OK"), GTK_RESPONSE_OK,
                            NULL);
  g_object_set_data (G_OBJECT (dialog), "extension-manager", gimp->extension_manager);

  widget = gtk_window_get_titlebar (GTK_WINDOW (dialog));
  if (widget)
    gtk_header_bar_set_show_close_button (GTK_HEADER_BAR (widget),
                                          FALSE);

  g_signal_connect (dialog, "response",
                    G_CALLBACK (extensions_dialog_response),
                    dialog);

  bar = gtk_info_bar_new ();
  gtk_widget_set_no_show_all (bar, TRUE);
  gtk_box_pack_start (GTK_BOX (gtk_dialog_get_content_area (GTK_DIALOG (dialog))),
                      bar, FALSE, FALSE, 0);
  gtk_widget_set_visible (bar, FALSE);
  gtk_info_bar_set_show_close_button (GTK_INFO_BAR (bar), TRUE);
  g_object_set_data (G_OBJECT (dialog), "info-bar", bar);

  g_signal_connect (bar, "response",
                    G_CALLBACK (extensions_dialog_bar_response),
                    dialog);

  label = gtk_label_new ("");
  gtk_container_add (GTK_CONTAINER (gtk_info_bar_get_content_area (GTK_INFO_BAR (bar))), label);
  gtk_widget_set_visible (label, TRUE);
  g_object_set_data (G_OBJECT (dialog), "info-label", label);

  stack = gtk_stack_new ();
  g_object_set_data (G_OBJECT (dialog), "top-stack", stack);
  gtk_stack_set_transition_type (GTK_STACK (stack),
                                 gimp_widget_animation_enabled ()        ?
                                   GTK_STACK_TRANSITION_TYPE_SLIDE_RIGHT :
                                   GTK_STACK_TRANSITION_TYPE_NONE);
  gtk_box_pack_start (GTK_BOX (gtk_dialog_get_content_area (GTK_DIALOG (dialog))),
                      stack, TRUE, TRUE, 0);
  gtk_widget_set_visible (stack, TRUE);

  /* The extension lists. */

  stacked = gimp_prefs_box_new ();
  g_object_set_data (G_OBJECT (dialog), "prefs-box", stacked);
  gtk_container_set_border_width (GTK_CONTAINER (stacked), 12);
  gtk_stack_add_named (GTK_STACK (stack), stacked,
                       GIMP_EXTENSION_LIST_STACK_CHILD);
  gtk_widget_set_visible (stacked, TRUE);

  vbox = gimp_prefs_box_add_page (GIMP_PREFS_BOX (stacked),
                                  "system-software-install",
                                  /*"gimp-extensions-installed",*/
                                  _("Installed Extensions"),
                                  _("Installed Extensions"),
                                  GIMP_HELP_EXTENSIONS_INSTALLED,
                                  NULL,
                                  &top_iter);

  list = gimp_extension_list_new (gimp->extension_manager);
  g_object_set_data (G_OBJECT (dialog), "user-extensions", list);
  g_signal_connect (list, "extension-activated",
                    G_CALLBACK (extensions_dialog_extension_activated),
                    stack);
  gimp_extension_list_show_user (GIMP_EXTENSION_LIST (list));
  gtk_box_pack_start (GTK_BOX (vbox), list, TRUE, TRUE, 1);
  gtk_widget_set_visible (list, TRUE);

  vbox = gimp_prefs_box_add_page (GIMP_PREFS_BOX (stacked),
                                  "system-software-install",
                                  _("System Extensions"),
                                  _("System Extensions"),
                                  GIMP_HELP_EXTENSIONS_SYSTEM,
                                  NULL,
                                  &top_iter);

  list = gimp_extension_list_new (gimp->extension_manager);
  g_object_set_data (G_OBJECT (dialog), "system-extensions", list);
  g_signal_connect (list, "extension-activated",
                    G_CALLBACK (extensions_dialog_extension_activated),
                    stack);
  gimp_extension_list_show_system (GIMP_EXTENSION_LIST (list));
  gtk_box_pack_start (GTK_BOX (vbox), list, TRUE, TRUE, 1);
  gtk_widget_set_visible (list, TRUE);

  vbox = gimp_prefs_box_add_page (GIMP_PREFS_BOX (stacked),
                                  "system-software-install",
                                  _("Install Extensions"),
                                  _("Install Extensions"),
                                  GIMP_HELP_EXTENSIONS_INSTALL,
                                  NULL,
                                  &top_iter);

  list = gimp_extension_list_new (gimp->extension_manager);
  g_signal_connect (list, "extension-activated",
                    G_CALLBACK (extensions_dialog_extension_activated),
                    stack);
  gimp_extension_list_show_search (GIMP_EXTENSION_LIST (list), NULL);
  gtk_box_pack_end (GTK_BOX (vbox), list, TRUE, TRUE, 1);
  gtk_widget_set_visible (list, TRUE);

  hbox = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 1);
  gtk_box_pack_start (GTK_BOX (vbox), hbox, FALSE, FALSE, 1);
  gtk_widget_set_visible (hbox, TRUE);

  widget = gtk_label_new (_("Search extension:"));
  gtk_box_pack_start (GTK_BOX (hbox), widget, FALSE, FALSE, 1);
  gtk_widget_set_visible (widget, TRUE);

  widget = gtk_entry_new ();
  gtk_entry_set_icon_from_icon_name (GTK_ENTRY (widget),
                                     GTK_ENTRY_ICON_SECONDARY,
                                     "edit-find");
  gtk_entry_set_icon_activatable (GTK_ENTRY (widget),
                                  GTK_ENTRY_ICON_SECONDARY,
                                  TRUE);
  gtk_entry_set_icon_sensitive (GTK_ENTRY (widget),
                                GTK_ENTRY_ICON_SECONDARY,
                                TRUE);
  gtk_entry_set_icon_tooltip_text (GTK_ENTRY (widget),
                                   GTK_ENTRY_ICON_SECONDARY,
                                   _("Search extensions matching these keywords"));
  g_signal_connect (widget, "activate",
                    G_CALLBACK (extensions_dialog_search_activate),
                    list);
  g_signal_connect (widget, "icon-press",
                    G_CALLBACK (extensions_dialog_search_icon_pressed),
                    list);

  gtk_box_pack_start (GTK_BOX (hbox), widget, TRUE, TRUE, 1);
  gtk_widget_set_visible (widget, TRUE);

  /* The extension details. */

  stacked = gimp_extension_details_new ();
  gtk_stack_add_named (GTK_STACK (stack), stacked,
                       GIMP_EXTENSION_DETAILS_STACK_CHILD);
  gtk_widget_set_visible (stacked, TRUE);

  gtk_stack_set_visible_child_name (GTK_STACK (stack),
                                    GIMP_EXTENSION_LIST_STACK_CHILD);
  return dialog;
}

void
extensions_dialog_error (GtkWidget   *dialog,
                         const gchar *message)
{
  GtkWidget *bar;
  GtkLabel  *label;

  extensions_dialog_reset_bar (dialog);

  bar     = g_object_get_data (G_OBJECT (dialog), "info-bar");
  label   = g_object_get_data (G_OBJECT (dialog), "info-label");
  g_return_if_fail (GTK_IS_INFO_BAR (bar) && GTK_IS_LABEL (label));

  gtk_label_set_text (label, message);
  gtk_info_bar_set_default_response (GTK_INFO_BAR (bar), GTK_RESPONSE_CLOSE);
  gtk_info_bar_set_message_type (GTK_INFO_BAR (bar), GTK_MESSAGE_ERROR);

  gtk_widget_set_visible (bar, TRUE);
  gtk_info_bar_set_revealed (GTK_INFO_BAR (bar), TRUE);
}

void
extensions_dialog_installed (GtkWidget     *dialog,
                             GimpExtension *extension)
{
  gchar     *message;
  GtkWidget *bar;
  GtkLabel  *label;

  extensions_dialog_reset_bar (dialog);
  extensions_dialog_highlight_extension (dialog, extension);

  bar     = g_object_get_data (G_OBJECT (dialog), "info-bar");
  label   = g_object_get_data (G_OBJECT (dialog), "info-label");
  g_return_if_fail (GTK_IS_INFO_BAR (bar) && GTK_IS_LABEL (label));

  message = g_strdup_printf (_("You just installed: %s (%s)"),
                             gimp_extension_get_name (extension),
                             gimp_object_get_name (extension));
  gtk_label_set_text (label, message);
  gtk_info_bar_set_default_response (GTK_INFO_BAR (bar), GTK_RESPONSE_CLOSE);
  gtk_info_bar_set_message_type (GTK_INFO_BAR (bar), GTK_MESSAGE_INFO);

  gtk_widget_set_visible (bar, TRUE);
  gtk_info_bar_set_revealed (GTK_INFO_BAR (bar), TRUE);
}

void
extensions_dialog_delay_install (GtkWidget   *dialog,
                                 const gchar *extension_id,
                                 const gchar *extension_version,
                                 GFile       *extension_file)
{
  GimpExtensionManager *manager;
  GimpExtension        *extension;
  GtkWidget            *bar;
  GtkWidget            *button;
  GtkLabel             *label;
  gchar                *msg;
  gint                  default_response = GTK_RESPONSE_CLOSE;
  const gchar          *button_text;
  const gchar          *installed_version;

  extensions_dialog_reset_bar (dialog);

  manager = g_object_get_data (G_OBJECT (dialog), "extension-manager");
  bar     = g_object_get_data (G_OBJECT (dialog), "info-bar");
  label   = g_object_get_data (G_OBJECT (dialog), "info-label");
  g_return_if_fail (GIMP_IS_EXTENSION_MANAGER (manager) && GTK_IS_INFO_BAR (bar) && GTK_IS_LABEL (label));

  extension = gimp_extension_manager_find (manager, extension_id);
  g_return_if_fail (GIMP_IS_EXTENSION (extension));

  g_object_set_data_full (G_OBJECT (dialog), "delayed-extension-id",      g_strdup (extension_id),       g_free);
  g_object_set_data_full (G_OBJECT (dialog), "delayed-extension-version", g_strdup (extension_version),  g_free);
  g_object_set_data_full (G_OBJECT (dialog), "delayed-extension-file",    g_object_ref (extension_file), g_object_unref);

  installed_version = gimp_extension_get_version (extension);
  if (gimp_appstream_cmp_versions (installed_version, extension_version) > 0)
    {
      msg = g_strdup_printf (_("The extension \"%s\" (version %s) is already installed. "
                               "You are trying to downgrade to version %s. Proceed anyway?"),
                             extension_id, installed_version, extension_version);
      button_text = _("Downgrade");
    }
  else if (gimp_appstream_cmp_versions (installed_version, extension_version) < 0)
    {
      msg = g_strdup_printf (_("The extension \"%s\" (version %s) is already installed. "
                               "Upgrade to version %s?"),
                             extension_id, installed_version, extension_version);
      /* Only case where it makes sense to have OK as response. */
      default_response = GTK_RESPONSE_OK;
      button_text = _("Upgrade");
    }
  else
    {
      msg = g_strdup_printf (_("The extension \"%s\" (version %s) is already installed. "
                               "Overwrite?"),
                             extension_id, extension_version);
      button_text = _("Overwrite");
    }

  gtk_label_set_text (label, msg);
  button = gtk_info_bar_add_button (GTK_INFO_BAR (bar), button_text, GTK_RESPONSE_OK);
  g_object_set_data (G_OBJECT (dialog), "info-bar-ok", button);
  gtk_info_bar_set_default_response (GTK_INFO_BAR (bar), default_response);
  gtk_info_bar_set_message_type (GTK_INFO_BAR (bar), GTK_MESSAGE_QUESTION);

  gtk_widget_set_visible (bar, TRUE);
  gtk_info_bar_set_revealed (GTK_INFO_BAR (bar), TRUE);

  g_free (msg);
}


/* Private functions */

static void
extensions_dialog_response (GtkWidget  *widget,
                            gint        response_id,
                            GtkWidget  *dialog)
{
  gtk_widget_destroy (dialog);
}

static void
extensions_dialog_search_activate (GtkEntry *entry,
                                   gpointer  user_data)
{
  GimpExtensionList *list = user_data;

  gimp_extension_list_show_search  (list, gtk_entry_get_text (entry));
}

static void
extensions_dialog_search_icon_pressed (GtkEntry             *entry,
                                       GtkEntryIconPosition  icon_pos,
                                       GdkEvent             *event,
                                       gpointer              user_data)
{
  extensions_dialog_search_activate (entry, user_data);
}

static void
extensions_dialog_extension_activated (GimpExtensionList *list,
                                       GimpExtension     *extension,
                                       GtkStack          *stack)
{
  GtkWidget *dialog = gtk_widget_get_toplevel (GTK_WIDGET (stack));
  GtkWidget *header_bar;
  GtkWidget *widget;

  /* Add a back button to the dialogue. */
  header_bar = gtk_window_get_titlebar (GTK_WINDOW (dialog));
  widget = gtk_button_new_from_icon_name ("go-previous", GTK_ICON_SIZE_SMALL_TOOLBAR);
  g_signal_connect (widget, "clicked",
                    G_CALLBACK (extensions_dialog_back_button_clicked),
                    stack);
  gtk_widget_set_visible (widget, TRUE);

  if (header_bar)
    {
      gtk_header_bar_pack_start (GTK_HEADER_BAR (header_bar), widget);
    }
  else
    {
      GtkWidget *content_area;

      content_area = gtk_dialog_get_content_area (GTK_DIALOG (dialog));
      gtk_container_add (GTK_CONTAINER (content_area), widget);
    }

  /* Show the details of the extension. */
  widget = gtk_stack_get_child_by_name (stack, GIMP_EXTENSION_DETAILS_STACK_CHILD);
  gimp_extension_details_set (GIMP_EXTENSION_DETAILS (widget),
                              extension);

  gtk_stack_set_visible_child_name (stack,
                                    GIMP_EXTENSION_DETAILS_STACK_CHILD);
}

static void
extensions_dialog_back_button_clicked (GtkButton *button,
                                       GtkStack  *stack)
{
  gtk_stack_set_visible_child_name (stack,
                                    GIMP_EXTENSION_LIST_STACK_CHILD);
  gtk_widget_destroy (GTK_WIDGET (button));
}

static void
extensions_dialog_reset_bar (GtkWidget *dialog)
{
  GtkWidget *widget;

  widget = g_object_get_data (G_OBJECT (dialog), "user-extensions");
  gimp_extension_list_highlight_none (GIMP_EXTENSION_LIST (widget));
  widget = g_object_get_data (G_OBJECT (dialog), "system-extensions");
  gimp_extension_list_highlight_none (GIMP_EXTENSION_LIST (widget));

  widget = g_object_get_data (G_OBJECT (dialog), "info-bar");
  gtk_widget_set_visible (widget, FALSE);

  widget = g_object_get_data (G_OBJECT (dialog), "info-bar-ok");
  if (widget)
    gtk_widget_destroy (widget);
  g_object_set_data (G_OBJECT (dialog), "info-bar-ok", NULL);
}

static void
extensions_dialog_bar_response (GtkInfoBar *bar,
                                gint        response_id,
                                GtkWidget  *dialog)
{
  GimpExtensionManager *manager;
  const gchar          *extension_id;
  const gchar          *extension_version;
  GFile                *extension_file;
  GError               *error = NULL;

  manager           = g_object_get_data (G_OBJECT (dialog), "extension-manager");
  extension_id      = g_object_get_data (G_OBJECT (dialog), "delayed-extension-id");
  extension_version = g_object_get_data (G_OBJECT (dialog), "delayed-extension-version");
  extension_file    = g_object_get_data (G_OBJECT (dialog), "delayed-extension-file");
  switch (response_id)
    {
    case GTK_RESPONSE_OK:
      if (! gimp_extension_manager_install_from_file (manager, extension_id, extension_version,
                                                      extension_file, TRUE, &error))
        {
          extensions_dialog_error (dialog, error->message);
          g_clear_error (&error);
          break;
        }
      /* Pass-through */
    case GTK_RESPONSE_CLOSE:
      extensions_dialog_reset_bar (dialog);
      break;
    default:
      g_return_if_reached ();
    }
}

static void
extensions_dialog_highlight_extension (GtkWidget     *dialog,
                                       GimpExtension *extension)
{
  GtkWidget *list;
  GtkWidget *stack;
  GtkWidget *box;

  stack = g_object_get_data (G_OBJECT (dialog), "top-stack");
  gtk_stack_set_visible_child_name (GTK_STACK (stack), GIMP_EXTENSION_LIST_STACK_CHILD);

  box = g_object_get_data (G_OBJECT (dialog), "prefs-box");
  gimp_prefs_box_show_page (GIMP_PREFS_BOX (box), GIMP_HELP_EXTENSIONS_INSTALLED);
  list = g_object_get_data (G_OBJECT (dialog), "user-extensions");
  if (! gimp_extension_list_highlight (GIMP_EXTENSION_LIST (list), extension))
    {
      gimp_prefs_box_show_page (GIMP_PREFS_BOX (box), GIMP_HELP_EXTENSIONS_SYSTEM);
      list = g_object_get_data (G_OBJECT (dialog), "system-extensions");
      gimp_extension_list_highlight (GIMP_EXTENSION_LIST (list), extension);
    }
}
