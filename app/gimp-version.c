/* GIMP - The GNU Image Manipulation Program
 * Copyright (C) 1995 Spencer Kimball and Peter Mattis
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

#include <string.h>

#include <glib.h>
#include <cairo.h>
#include <fontconfig/fontconfig.h>
#include <pango/pango.h>
#include <pango/pangoft2.h>
#include <gdk-pixbuf/gdk-pixbuf.h>
#include <gexiv2/gexiv2.h>
#include <exiv2/exv_conf.h>
#include <gegl.h>

#ifndef GIMP_CONSOLE_COMPILATION
#include <gtk/gtk.h>
#endif

#include "libgimpbase/gimpbase.h"

#include "about.h"
#include "git-version.h"

#include "gimp-intl.h"
#include "gimp-version.h"


static gchar * gimp_library_version          (const gchar *package,
                                              gint         build_time_major,
                                              gint         build_time_minor,
                                              gint         build_time_micro,
                                              gint         run_time_major,
                                              gint         run_time_minor,
                                              gint         run_time_micro,
                                              gboolean     localized);
static gchar * gimp_library_versions         (gboolean     localized);
static gchar * gimp_snap_info                (void);
static void    gimp_version_get_release_info (gint        *package_revision,
                                              gboolean    *package_check_update);

void
gimp_version_show (gboolean be_verbose)
{
  gchar *version = gimp_version (be_verbose, TRUE);

  g_print ("%s", version);

  g_free (version);
}

gchar *
gimp_version (gboolean be_verbose,
              gboolean localized)
{
  gchar *version;
  gchar *temp;

  version = g_strdup_printf (localized ? _("%s version %s") : "%s version %s",
                             GIMP_NAME, GIMP_VERSION);;
  temp = g_strconcat (version, "\n", NULL);
  g_free (version);
  version = temp;

  if (be_verbose)
    {
      gchar *verbose_info;
      gchar *lib_versions;
      gchar *flatpak_info = NULL;
      gchar *snap_info    = NULL;

      lib_versions = gimp_library_versions (localized);
      verbose_info = g_strdup_printf ("git-describe: %s\n"
                                      "Build: %s rev %d for %s\n"
#ifdef GIMP_MR_ID
                                      "Merge request: %s/-/merge_requests/%d\n"
#endif
                                      "# C compiler #\n%s\n"
                                      "# Libraries #\n%s",
                                      GIMP_GIT_VERSION,
                                      GIMP_BUILD_ID,
                                      gimp_version_get_revision (),
                                      GIMP_BUILD_PLATFORM_FAMILY,
#ifdef GIMP_MR_ID
                                      GIMP_GITLAB_URL, GIMP_MR_ID,
#endif
                                      CC_VERSION,
                                      lib_versions);
      g_free (lib_versions);

      /* This file should be available at root path in a flatpak
       * environment. Just add its contents to the verbose output if it
       * exists. Silently ignore otherwise.
       */
      if (g_file_get_contents ("/.flatpak-info", &flatpak_info, NULL, NULL))
        {
          temp = g_strdup_printf ("\n# Flatpak info #\n%s",
                                  flatpak_info);
          g_free (flatpak_info);
          flatpak_info = temp;
        }

      snap_info = gimp_snap_info ();

      temp = g_strconcat (version, verbose_info,
                          flatpak_info ? flatpak_info : "",
                          snap_info ? snap_info : "",
                          NULL);
      g_free (version);
      g_free (verbose_info);
      g_free (flatpak_info);
      g_free (snap_info);

      version = temp;
    }

  return version;
}

gint
gimp_version_get_revision (void)
{
  gint revision;

  gimp_version_get_release_info (&revision, NULL);

  return revision;
}

gboolean
gimp_version_check_update (void)
{
  gboolean check_update;

  gimp_version_get_release_info (NULL, &check_update);

  return check_update;
}

static gchar *
gimp_library_version (const gchar *package,
                      gint         build_time_major,
                      gint         build_time_minor,
                      gint         build_time_micro,
                      gint         run_time_major,
                      gint         run_time_minor,
                      gint         run_time_micro,
                      gboolean     localized)
{
  gchar *lib_version;
  gchar *build_time_version;
  gchar *run_time_version;

  build_time_version = g_strdup_printf ("%d.%d.%d",
                                        build_time_major,
                                        build_time_minor,
                                        build_time_micro);
  run_time_version = g_strdup_printf ("%d.%d.%d",
                                      run_time_major,
                                      run_time_minor,
                                      run_time_micro);

  /* show versions of libraries used by GIMP */
  lib_version = g_strdup_printf (localized ?
                                 _("using %s version %s (compiled against version %s)") :
                                 "using %s version %s (compiled against version %s)",
                                 package, run_time_version, build_time_version);
  g_free (run_time_version);
  g_free (build_time_version);

  return lib_version;
}

static gchar *
gimp_library_versions (gboolean localized)
{
  gchar *lib_versions;
  gchar *lib_version;
  gchar *temp;
  gint   babl_major_version;
  gint   babl_minor_version;
  gint   babl_micro_version;
  gint   gegl_major_version;
  gint   gegl_minor_version;
  gint   gegl_micro_version;

  babl_get_version (&babl_major_version,
                    &babl_minor_version,
                    &babl_micro_version);

  lib_versions = gimp_library_version ("babl",
                                       BABL_MAJOR_VERSION,
                                       BABL_MINOR_VERSION,
                                       BABL_MICRO_VERSION,
                                       babl_major_version,
                                       babl_minor_version,
                                       babl_micro_version,
                                       localized);

  gegl_get_version (&gegl_major_version,
                    &gegl_minor_version,
                    &gegl_micro_version);

  lib_version = gimp_library_version ("GEGL",
                                       GEGL_MAJOR_VERSION,
                                       GEGL_MINOR_VERSION,
                                       GEGL_MICRO_VERSION,
                                       gegl_major_version,
                                       gegl_minor_version,
                                       gegl_micro_version,
                                       localized);

  temp = g_strdup_printf ("%s\n%s", lib_versions, lib_version);
  g_free (lib_versions);
  g_free (lib_version);
  lib_versions = temp;

  lib_version = gimp_library_version ("GLib",
                                      GLIB_MAJOR_VERSION,
                                      GLIB_MINOR_VERSION,
                                      GLIB_MICRO_VERSION,
                                      glib_major_version,
                                      glib_minor_version,
                                      glib_micro_version,
                                      localized);
  temp = g_strdup_printf ("%s\n%s", lib_versions, lib_version);
  g_free (lib_versions);
  g_free (lib_version);
  lib_versions = temp;

  lib_version = gimp_library_version ("GdkPixbuf",
                                      GDK_PIXBUF_MAJOR,
                                      GDK_PIXBUF_MINOR,
                                      GDK_PIXBUF_MICRO,
                                      gdk_pixbuf_major_version,
                                      gdk_pixbuf_minor_version,
                                      gdk_pixbuf_micro_version,
                                      localized);
  temp = g_strdup_printf ("%s\n%s", lib_versions, lib_version);
  g_free (lib_versions);
  g_free (lib_version);
  lib_versions = temp;

#ifndef GIMP_CONSOLE_COMPILATION
  lib_version = gimp_library_version ("GTK+",
                                      GTK_MAJOR_VERSION,
                                      GTK_MINOR_VERSION,
                                      GTK_MICRO_VERSION,
                                      gtk_major_version,
                                      gtk_minor_version,
                                      gtk_micro_version,
                                      localized);
  temp = g_strdup_printf ("%s\n%s", lib_versions, lib_version);
  g_free (lib_versions);
  g_free (lib_version);
  lib_versions = temp;
#endif

  lib_version = gimp_library_version ("Pango",
                                      PANGO_VERSION_MAJOR,
                                      PANGO_VERSION_MINOR,
                                      PANGO_VERSION_MICRO,
                                      pango_version () / 100 / 100,
                                      pango_version () / 100 % 100,
                                      pango_version () % 100,
                                      localized);
  temp = g_strdup_printf ("%s\n%s", lib_versions, lib_version);
  g_free (lib_versions);
  g_free (lib_version);
  lib_versions = temp;

  lib_version = gimp_library_version ("Fontconfig",
                                      FC_MAJOR, FC_MINOR, FC_REVISION,
                                      FcGetVersion () / 100 / 100,
                                      FcGetVersion () / 100 % 100,
                                      FcGetVersion () % 100,
                                      localized);
  temp = g_strdup_printf ("%s\n%s", lib_versions, lib_version);
  g_free (lib_versions);
  g_free (lib_version);
  lib_versions = temp;

  lib_version = g_strdup_printf (localized ?
                                 _("using %s version %s (compiled against version %s)") :
                                 "using %s version %s (compiled against version %s)",
                                 "Cairo", cairo_version_string (), CAIRO_VERSION_STRING);
  temp = g_strdup_printf ("%s\n%s", lib_versions, lib_version);
  g_free (lib_versions);
  g_free (lib_version);
  lib_versions = temp;

  lib_version = gimp_library_version ("gexiv2",
                                      GEXIV2_MAJOR_VERSION,
                                      GEXIV2_MINOR_VERSION,
                                      GEXIV2_MICRO_VERSION,
                                      gexiv2_get_version () / 100 / 100,
                                      gexiv2_get_version () / 100 % 100,
                                      gexiv2_get_version () % 100,
                                      localized);
  temp = g_strdup_printf ("%s\n%s", lib_versions, lib_version);
  g_free (lib_versions);
  g_free (lib_version);
  lib_versions = temp;

  lib_version = g_strdup_printf (localized ?
                                 _("using %s version %s") :
                                 "using %s version %s",
                                 "exiv2", EXV_PACKAGE_VERSION);
  temp = g_strdup_printf ("%s\n%s\n", lib_versions, lib_version);
  g_free (lib_versions);
  g_free (lib_version);
  lib_versions = temp;

  return lib_versions;
}

static gchar *
gimp_snap_info (void)
{
  GString     *info;
  const gchar *snap_path;
  const gchar *value;
  gchar       *core_os;
  gchar       *plugins_path;
  GDir        *plugins_dir;
  gchar       *apparmor    = NULL;
  gchar       *stdout_buf  = NULL;
  gint         wait_status = 0;

  snap_path = g_getenv ("SNAP");
  if (! snap_path || ! g_file_test (snap_path, G_FILE_TEST_IS_DIR))
    return NULL;

  /* Application section */
  info = g_string_new ("\n# Snap info #\n[Application]\n");

  value = g_getenv ("SNAP_NAME");
  if (value && value[0] != '\0')
    g_string_append_printf (info, "name=%s\n", value);

  value = g_getenv ("SNAP_APP_COMMON_ID");
  if (value && value[0] != '\0')
    g_string_append_printf (info, "common-id=%s\n", value);

  core_os = g_get_os_info (G_OS_INFO_KEY_PRETTY_NAME);
  if (core_os && core_os[0] != '\0')
    g_string_append_printf (info, "base=%s\n", core_os);
  g_free (core_os);

  /* Instance section */
  g_string_append (info, "\n[Instance]\n");

  value = g_getenv ("SNAP_INSTANCE_NAME");
  if (value && value[0] != '\0')
    g_string_append_printf (info, "instance-name=%s\n", value);

  value = g_getenv ("SNAP_USER_DATA");
  if (value && value[0] != '\0')
    g_string_append_printf (info, "instance-path=%s\n", value);

  g_string_append_printf (info, "app-path=%s\n", snap_path);

  value = g_getenv ("SNAP_REVISION");
  if (value && value[0] != '\0')
    g_string_append_printf (info, "app-revision=%s\n", value);

  plugins_path = g_build_filename (snap_path, "gimp-plugins", NULL);
  plugins_dir  = g_dir_open (plugins_path, 0, NULL);
  if (plugins_dir)
    {
      GString     *plugins = g_string_new (NULL);
      const gchar *name;

      while ((name = g_dir_read_name (plugins_dir)) != NULL)
        {
          gchar *subdir_path = g_build_filename (plugins_path, name, NULL);
          GDir  *subdir      = (name[0] != '.') ? g_dir_open (subdir_path, 0, NULL) : NULL;

          if (subdir)
            {
              const gchar *child;

              while ((child = g_dir_read_name (subdir)) != NULL)
                {
                  gsize  len = strlen (name);
                  gchar *child_path;

                  if (! g_str_has_prefix (child, name) ||
                      (child[len] != '\0' && child[len] != '.'))
                    continue;

                  child_path = g_build_filename (subdir_path, child, NULL);
                  if (g_file_test (child_path, G_FILE_TEST_IS_EXECUTABLE) &&
                      ! g_file_test (child_path, G_FILE_TEST_IS_DIR))
                    {
                      g_string_append_printf (plugins, "%s%s", plugins->len ? ";" : "", name);
                      g_free (child_path);
                      break;
                    }
                  g_free (child_path);
                }
              g_dir_close (subdir);
            }
          g_free (subdir_path);
        }

      if (plugins->len > 0)
        g_string_append_printf (info, "app-plugins=%s\n", plugins->str);

      g_string_free (plugins, TRUE);
      g_dir_close (plugins_dir);
    }
  g_free (plugins_path);

  value = g_getenv ("SNAP_LIBRARY_PATH");
  if (value && value[0] != '\0')
    g_string_append_printf (info, "library-path=%s\n", value);

  if (g_spawn_sync (NULL, (gchar **) (const gchar *[]) { "snapctl", "refresh", "--tracking", NULL }, NULL,
                    G_SPAWN_SEARCH_PATH | G_SPAWN_STDERR_TO_DEV_NULL,
                    NULL, NULL, &stdout_buf, NULL, &wait_status, NULL))
    {
      if (g_spawn_check_wait_status (wait_status, NULL) && stdout_buf)
        {
          gchar *channel = stdout_buf;

          if (g_str_has_prefix (channel, "channel:"))
            channel += 8;

          g_strstrip (channel);
          if (channel[0] != '\0' && g_strcmp0 (channel, "null") != 0)
            g_string_append_printf (info, "channel=%s\n", channel);
        }
      g_clear_pointer (&stdout_buf, g_free);
    }

  value = g_getenv ("SNAP_ARCH");
  if (value && value[0] != '\0')
    g_string_append_printf (info, "arch=%s\n", value);

  if (g_spawn_sync (NULL, (gchar **) (const gchar *[]) { "snapctl", "version", NULL }, NULL,
                    G_SPAWN_SEARCH_PATH | G_SPAWN_STDERR_TO_DEV_NULL,
                    NULL, NULL, &stdout_buf, NULL, &wait_status, NULL))
    {
      /* `snapctl version` is available on snapd >= 2.73 */
      if (g_spawn_check_wait_status (wait_status, NULL) && stdout_buf)
        {
          gchar **lines = g_strsplit (stdout_buf, "\n", -1);
          gint    i;

          for (i = 0; lines[i] != NULL; i++)
            {
              gchar *line = g_strstrip (lines[i]);

              if (g_str_has_prefix (line, "snapd") && g_ascii_isspace (line[5]))
                {
                  gchar *ver = g_strstrip (line + 5);

                  if (ver[0] != '\0')
                    g_string_append_printf (info, "snapd-version=%s\n", ver);
                  break;
                }
            }
          g_strfreev (lines);
        }
      g_clear_pointer (&stdout_buf, g_free);
    }

  /* Context section */
  g_string_append (info, "\n[Context]\n");

  /* /proc/self/attr/* is denied by snapd's default AppArmor profile,
   * whereas /sys/module/apparmor/parameters/enabled is explicitly allowed.
   */
  if (g_file_get_contents ("/sys/module/apparmor/parameters/enabled", &apparmor, NULL, NULL))
    {
      g_strstrip (apparmor);
      g_string_append_printf (info, "apparmor=%s\n",
                              g_strcmp0 (apparmor, "Y") == 0 ? "enabled" : "disabled");
      g_free (apparmor);
    }
  else
    {
      g_string_append (info, "apparmor=disabled\n");
    }

  if (g_spawn_sync (NULL, (gchar **) (const gchar *[]) { "snapctl", "is-connected", "--list", NULL }, NULL,
                    G_SPAWN_SEARCH_PATH | G_SPAWN_STDERR_TO_DEV_NULL,
                    NULL, NULL, &stdout_buf, NULL, &wait_status, NULL))
    {
      if (g_spawn_check_wait_status (wait_status, NULL) && stdout_buf)
        {
          g_strstrip (stdout_buf);
          if (stdout_buf[0] != '\0')
            {
              g_strdelimit (stdout_buf, "\n", ';');
              g_string_append_printf (info, "interfaces=%s\n", stdout_buf);
            }
        }
      g_clear_pointer (&stdout_buf, g_free);
    }

  return g_string_free (info, FALSE);
}

static void
gimp_version_get_release_info (gint     *package_revision,
                               gboolean *package_check_update)
{
  static gint     revision     = -1;
  static gboolean check_update = FALSE;

  if (revision == -1)
    {
      GKeyFile *key_file;
      gchar    *gimp_release;

      revision = 0;
      key_file = g_key_file_new ();

      /* The gimp-release file is inspired by /etc/os-release and similar
       * distribution files. Right now its main use is to number the package
       * revision. This information is not a build variable because a new
       * package version does not necessarily imply a rebuild (maybe just
       * installed data or dependencies change).
       */
      gimp_release = g_build_filename (gimp_data_directory (), "gimp-release", NULL);
      /* Absence of the file is not an error. Actually most third-party
       * builds probably won't install such file.
       */
      if (g_key_file_load_from_file (key_file, gimp_release, G_KEY_FILE_NONE, NULL))
        {
          check_update = TRUE;

          if (g_key_file_has_key (key_file, "package", "revision", NULL))
            revision = g_key_file_get_integer (key_file, "package", "revision", NULL);

          if (g_key_file_has_key (key_file, "package", "check-update", NULL))
            check_update = g_key_file_get_boolean (key_file, "package", "check-update", NULL);
        }
      g_key_file_free (key_file);
      g_free (gimp_release);
    }

  if (package_revision)
    *package_revision = revision;
  if (package_check_update)
    *package_check_update = check_update;
}
