/* GIMP - The GNU Image Manipulation Program
 * Copyright (C) 1995 Spencer Kimball and Peter Mattis
 *
 * extension-dialog.h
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

#pragma once


GtkWidget * extensions_dialog_new             (Gimp          *gimp);

void        extensions_dialog_error           (GtkWidget     *dialog,
                                               const gchar   *message);
void        extensions_dialog_delay_install   (GtkWidget     *dialog,
                                               const gchar   *extension_id,
                                               const gchar   *version,
                                               GFile         *extension_file);
void        extensions_dialog_blink_extension (GtkWidget     *dialog,
                                               GimpExtension *extension);
