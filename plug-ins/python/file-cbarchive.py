#!/usr/bin/env python3
# GIMP Plug-in for the Comic Book Archive File Format
# This program is free software: you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation; either version 3 of the License, or
# (at your option) any later version.
import io
import os
import sys
import tarfile
import tempfile
import zipfile
import xml.etree.ElementTree as ET

import gi

gi.require_version("Gimp", "3.0")
gi.require_version("GimpUi", "3.0")

from gi.repository import Gio, GLib, Gimp, GimpUi, GObject

SUPPORTED_FORMATS = ["jpg", "jpeg", "png", "tiff", "gif", "bmp"]

# Thumbnail functions
def thumbnail_cbz(procedure, file, thumb_size, args, data):
    tmp = None

    try:
        cbaffFile = zipfile.ZipFile(file.peek_path())
    except (OSError, zipfile.BadZipFile) as error:
        print(f"Could not open CBZ thumbnail archive: {error}")
        return None

    tempdir = tempfile.mkdtemp('gimp-plugin-comic-book-archive')
    try:
        file_info_list = cbaffFile.infolist()
        filename = None

        for file_info in file_info_list:
            if (not file_info.is_dir()
                and os.path.splitext(file_info.filename)[1].lower().lstrip('.')
                in SUPPORTED_FORMATS):
                filename = file_info.filename
                break

        if filename is None:
            print("No supported images found in archive")
            return None

        tmp = os.path.join(tempdir, 'tmp-' + os.path.basename(filename))

        with open(tmp, 'wb') as fid:
            fid.write(cbaffFile.read(filename))

        thumb_file = Gio.file_new_for_path(tmp)

        try:
            img = Gimp.file_load(Gimp.RunMode.NONINTERACTIVE, thumb_file)
        except Exception as error:
            print(f"Could not load thumbnail image {filename}: {error}")
            return None

        return Gimp.ValueArray.new_from_values([
            GObject.Value(Gimp.PDBStatusType, Gimp.PDBStatusType.SUCCESS),
            GObject.Value(Gimp.Image, img)
        ])

    finally:
        cbaffFile.close()

        if tmp and os.path.exists(tmp):
            os.remove(tmp)

        os.rmdir(tempdir)


def thumbnail_cbt(procedure, file, thumb_size, args, data):
    tmp = None

    try:
        cbaffFile = tarfile.open(file.peek_path(), 'r:*')
    except (OSError, tarfile.TarError) as error:
        print(f"Could not open CBT thumbnail archive: {error}")
        return None

    tempdir = tempfile.mkdtemp('gimp-plugin-comic-book-archive')
    try:
        file_info_list = cbaffFile.getmembers()
        filename = None

        for file_info in file_info_list:
            if (file_info.isfile()
                and os.path.splitext(file_info.name)[1].lower().lstrip('.')
                in SUPPORTED_FORMATS):
                filename = file_info
                break

        if filename is None:
            print("No supported images found in archive")
            return None

        extracted_file = cbaffFile.extractfile(filename)

        if extracted_file is None:
            print(f"Could not read thumbnail image: {filename.name}")
            return None

        tmp = os.path.join(tempdir, 'tmp-' + os.path.basename(filename.name))

        with extracted_file:
            with open(tmp, 'wb') as fid:
                fid.write(extracted_file.read())

        thumb_file = Gio.file_new_for_path(tmp)

        try:
            img = Gimp.file_load(Gimp.RunMode.NONINTERACTIVE, thumb_file)
        except Exception as error:
            print(f"Could not load thumbnail image {filename.name}: {error}")
            return None

        return Gimp.ValueArray.new_from_values([
            GObject.Value(Gimp.PDBStatusType, Gimp.PDBStatusType.SUCCESS),
            GObject.Value(Gimp.Image, img)
        ])

    finally:
        cbaffFile.close()

        if tmp and os.path.exists(tmp):
            os.remove(tmp)

        os.rmdir(tempdir)


# Loading functions
def load_cbz(procedure, run_mode, file, metadata, flags, config, data):
    try:
        compression = zipfile.ZipFile(file.peek_path())
    except (OSError, zipfile.BadZipFile) as error:
        print(f"Could not open CBZ archive: {error}")
        return procedure.new_return_values(Gimp.PDBStatusType.EXECUTION_ERROR,
                                           GLib.Error())
    return load_image(procedure, run_mode, file, metadata, flags, config, data, compression)


def load_cbt(procedure, run_mode, file, metadata, flags, config, data):
    try:
        compression = tarfile.open(file.peek_path(), 'r:*')
    except (OSError, tarfile.TarError) as error:
        print(f"Could not open CBT archive: {error}")
        return procedure.new_return_values(Gimp.PDBStatusType.EXECUTION_ERROR,
                                           GLib.Error())
    return load_image(procedure, run_mode, file, metadata, flags, config, data, compression)


def remove_temp_directory(tempdir):
    for name in os.listdir(tempdir):
        path = os.path.join(tempdir, name)

        if os.path.isdir(path):
            remove_temp_directory(path)
        else:
            os.remove(path)

    os.rmdir(tempdir)


def load_image(procedure, run_mode, file, metadata, flags, config, data, compression):
    if isinstance(compression, zipfile.ZipFile):
        file_info_list = compression.infolist()
    elif isinstance(compression, tarfile.TarFile):
        file_info_list = compression.getmembers()
    else:
        print("Unsupported archive type")
        return procedure.new_return_values(Gimp.PDBStatusType.EXECUTION_ERROR,
                                           GLib.Error()), flags
    layer_names = []


    for file_info in file_info_list:
        filename = ""

        if isinstance(compression, zipfile.ZipFile):
            filename = file_info.filename
            is_file = not file_info.is_dir()

        elif isinstance(compression, tarfile.TarFile):
            filename = file_info.name
            is_file = file_info.isfile()

        # Check if it is a supported image file
        if (
            is_file
            and os.path.splitext(filename)[1].lower().lstrip(".")
            in SUPPORTED_FORMATS
        ):
            layer_names.append(filename)

    layer_names.sort()

    tempdir = tempfile.mkdtemp('gimp-plugin-comic-book-archive')

    img = Gimp.Image.new(1, 1, Gimp.ImageBaseType.RGB)
    w, h = 1, 1
    for file in layer_names:

        if isinstance(compression, zipfile.ZipFile):
            tmp = os.path.join(tempdir, 'tmp-' + os.path.basename(file))
            with open(tmp, 'wb') as fid:
                fid.write(compression.read(file))
        elif (isinstance(compression, tarfile.TarFile)):
            compression.extract(file, tempdir)
            tmp = os.path.join(tempdir, file)

        # Call the Load Layer function and get the temporary image back as a Layer object
        pdb_proc = Gimp.get_pdb().lookup_procedure('gimp-file-load-layer')
        pdb_config = pdb_proc.create_config()
        pdb_config.set_property('run-mode', Gimp.RunMode.NONINTERACTIVE)
        pdb_config.set_property('image', img)
        pdb_config.set_property('file', Gio.file_new_for_path(tmp))

        result = pdb_proc.run(pdb_config)

        # Check whether GIMP successfully loaded the image
        status = result.index(0)

        if status != Gimp.PDBStatusType.SUCCESS:
            error = Gimp.get_pdb().get_last_error()
            print(f"Failed to load {file}: {error}")
            os.remove(tmp)
            continue

        # Get the actual layer
        layer = result.index(1)

        # Check that the returned object is a layer
        if not isinstance(layer, Gimp.Layer):
            print(f"Unexpected result for {file}: {layer}")
            os.remove(tmp)
            continue

        if (layer.get_width() <= 0
            or layer.get_width() > Gimp.MAX_IMAGE_SIZE
            or layer.get_height() <= 0
            or layer.get_height() > Gimp.MAX_IMAGE_SIZE
        ):
            print(f"Image dimensions too large: {file}")
            os.remove(tmp)
            continue

        # Get the layer dimensions
        w = max(w, layer.get_width())
        h = max(h, layer.get_height())

        # Set the layer name
        layer.set_name(file)

        # Insert the layer
        img.insert_layer(layer, None, -1)

        os.remove(tmp)

    # Resize the image to fit the layers
    img.resize(w, h, 0, 0)

    # Delete the temporary folder
    remove_temp_directory(tempdir)

    # Finally, send the completed image to the software to be drawn on the screen
    return Gimp.ValueArray.new_from_values([
        GObject.Value(Gimp.PDBStatusType, Gimp.PDBStatusType.SUCCESS),
        GObject.Value(Gimp.Image, img)
    ]), flags


# Saving functions
def save_cbz(procedure, run_mode, image, file, options, metadata, config, data):
    Gimp.progress_init("Exporting Comic Book Archive (cbz) image")
    cbaffFile = zipfile.ZipFile(file.peek_path() + '.tmpsave', 'w',
                                compression=zipfile.ZIP_STORED)
    tempdir = tempfile.mkdtemp('gimp-plugin-file-cbz')
    return save_image(procedure, run_mode, image, file, config,
                      tempdir, cbaffFile, 'python-fu-file-cbz-export')


def save_cbt(procedure, run_mode, image, file, options, metadata, config, data):
    Gimp.progress_init("Exporting Comic Book Archive (cbt) image")
    cbaffFile = tarfile.open(file.peek_path() + '.tmpsave', 'w')
    tempdir = tempfile.mkdtemp('gimp-plugin-file-cbt')
    return save_image(procedure, run_mode, image, file, config,
                      tempdir, cbaffFile, 'python-fu-file-cbt-export')


def save_image(procedure, run_mode, image, file, config,
               tempdir, cbaffFile, procedure_name):
    if run_mode == Gimp.RunMode.INTERACTIVE:
        GimpUi.init(procedure_name)

        dialog = GimpUi.ProcedureDialog(procedure=procedure, config=config)

        dialog.fill_box("comic-info-box", [
            "title",
            "series",
            "genre",
            "pagecount",
            "year",
            "month",
            "day",
            "tags"
        ])

        dialog.fill(["save-metadata", "comic-info-box", "format"])

        dialog.set_sensitive("comic-info-box", True, config, "save-metadata", False)

        if not dialog.run():
            dialog.destroy()
            return procedure.new_return_values(Gimp.PDBStatusType.CANCEL, GLib.Error())
        dialog.destroy()
    extension = config.get_property("format")
    file_extension = "." + extension

    # Save metadata only if the checkbox is checked
    if config.get_property('save-metadata'):
        day = config.get_property('day')

        if day != -1 and not 1 <= day <= 31:
            print("Invalid publication day. Enter -1 (unknown) or a day from 1 to 31.")
            cbaffFile.close()
            remove_temp_directory(tempdir)
            os.remove(file.peek_path() + '.tmpsave')

            return procedure.new_return_values(
                Gimp.PDBStatusType.EXECUTION_ERROR,
                GLib.Error()
            )
        # Create a xml file and add the user input from the GUI to it
        comic_info = ET.Element('ComicInfo')
        elements = {
            'Title': config.get_property('title'),
            'Series': config.get_property('series'),
            'Genre': config.get_property('genre'),
            'PageCount': config.get_property('pagecount'),
            'Year': config.get_property('year'),
            'Month': config.get_choice_id('month'),
            'Day': day,
            'Tags': config.get_property('tags'),
        }

        for tag, value in elements.items():
            child = ET.SubElement(comic_info, tag)
            child.text = str(value)

        # Convert the XML to a string and include the XML declaration
        xml = ET.tostring(comic_info, encoding='UTF-8', xml_declaration=True)

        # Write XML to the archive
        if isinstance(cbaffFile, zipfile.ZipFile):
            cbaffFile.writestr('ComicInfo.xml', xml)
        elif(isinstance(cbaffFile, tarfile.TarFile)):
            tarinfo = tarfile.TarInfo('ComicInfo.xml')
            tarinfo.size = len(xml)
            cbaffFile.addfile(tarinfo, io.BytesIO(xml))


    def store_layer(image, drawable, path):
        tmp = os.path.join(tempdir, 'tmp' + file_extension)
        archive_path = os.path.splitext(path)[0] + file_extension

        # Create a temporary image with the same dimensions and base type
        temp_image = Gimp.Image.new(image.get_width(),
                                    image.get_height(),
                                    image.get_base_type())

        # Copy the individual drawable into the temporary image
        temp_layer = Gimp.Layer.new_from_drawable(drawable, temp_image)

        # Preserve the layer's original position
        _, offset_x, offset_y = drawable.get_offsets()
        temp_layer.set_offsets(offset_x, offset_y)

        # Insert the copied layer
        temp_image.insert_layer(temp_layer, None, 0)

        # Export the temporary image in the selected format.
        success = Gimp.file_save(Gimp.RunMode.NONINTERACTIVE,
                                 temp_image,
                                 Gio.File.new_for_path(tmp))

        if success and os.path.exists(tmp):
            if isinstance(cbaffFile, zipfile.ZipFile):
                cbaffFile.write(tmp, archive_path)
            elif isinstance(cbaffFile, tarfile.TarFile):
                cbaffFile.add(tmp, archive_path)

            os.remove(tmp)
        else:
            print("Error exporting layer:", path)

        # Close the temporary image
        temp_image.delete()
    # Get all layers from the original image
    layers = image.get_layers()

    # Export each layer as an individual comic book page
    for page in layers:
        layer_name = page.get_name()
        store_layer(image, page, layer_name)

    # Close the archive
    cbaffFile.close()

    # Replace the temporary archive with the final file
    os.replace(file.peek_path() + '.tmpsave',
                file.peek_path())

    # Remove the temporary directory
    os.rmdir(tempdir)

    # Return success to GIMP
    return procedure.new_return_values(Gimp.PDBStatusType.SUCCESS,
                                       GLib.Error())

# GIMP plug-in registration
class FileComicBookArchive(Gimp.PlugIn):

    ## GimpPlugIn virtual methods ##
    def do_set_i18n(self, procname):
        return True, 'gimp30-python', None


    def do_query_procedures(self):
        return ['file-cbz-thumb',
                'file-cbz-load',
                'file-cbt-thumb',
                'file-cbt-load',
                'file-cbz-export',
                'file-cbt-export']


    def do_create_procedure(self, name):
        if name == 'file-cbz-load':
            procedure = Gimp.LoadProcedure.new(self, name,
                                               Gimp.PDBProcType.PLUGIN,
                                               load_cbz, None)
            procedure.set_menu_label('CBZ')
            procedure.set_documentation('load a Comic Book Archive (.cbz) file',
                                        'load a Comic Book Archive (.cbz) file',
                                        name)
            procedure.set_mime_types("application/vnd.comicbook+zip")
            procedure.set_extensions("cbz")
            procedure.set_thumbnail_loader('file-cbz-thumb')

        elif name == 'file-cbt-load':
            procedure = Gimp.LoadProcedure.new(self, name,
                                               Gimp.PDBProcType.PLUGIN,
                                               load_cbt, None)
            procedure.set_menu_label('CBT')
            procedure.set_documentation('load a Comic Book Archive (.cbt) file',
                                        'load a Comic Book Archive (.cbt) file',
                                        name)
            procedure.set_mime_types("application/vnd.comicbook+tar")
            procedure.set_extensions("cbt")
            procedure.set_thumbnail_loader('file-cbt-thumb')

        elif name == 'file-cbz-export' or name == 'file-cbt-export':
            if name == 'file-cbz-export':
                save_function = save_cbz
                archive_format = 'CBZ'
                extension = 'cbz'
            elif name == 'file-cbt-export':
                save_function = save_cbt
                archive_format = 'CBT'
                extension = 'cbt'

            procedure = Gimp.ExportProcedure.new(self, name, Gimp.PDBProcType.PLUGIN,
                                                 False, save_function, None)

            procedure.set_image_types("*")
            procedure.set_documentation(f'export a Comic Book Archive (.{extension}) file',
                                        f'export a Comic Book Archive (.{extension}) file',
                                        name)
            procedure.set_menu_label(archive_format)
            procedure.set_extensions(extension)

            procedure.add_boolean_argument("save-metadata",
                                            "Save ComicInfo",
                                            "Save comic book metadata in ComicInfo.xml",
                                            False,
                                            GObject.ParamFlags.READWRITE)

            procedure.add_string_argument("title", "Title", "Book title", "",
                                          GObject.ParamFlags.READWRITE)
            procedure.add_string_argument("series", "Series", "Series title", "",
                                          GObject.ParamFlags.READWRITE)
            procedure.add_string_argument("genre", "Genre", "Book genre", "",
                                          GObject.ParamFlags.READWRITE)

            procedure.add_int_argument("pagecount", "Page count", "Number of pages",
                                       0, GLib.MAXINT, 0,
                                       GObject.ParamFlags.READWRITE)

            procedure.add_int_argument("year", "Year", "Publication year",
                                       -1, 9999, -1,
                                       GObject.ParamFlags.READWRITE)

            month_choice = Gimp.Choice.new()
            month_choice.add("unspecified", -1, "Not specified",
                             "No publication month specified")

            months = [
                "January", "February", "March", "April",
                "May", "June", "July", "August",
                "September", "October", "November", "December"
            ]

            for month_id, month_name in enumerate(months, start=1):
                month_choice.add(month_name.lower(), month_id, month_name,
                                 f"Publication month: {month_name}")

            procedure.add_choice_argument("month", "Month", "Publication month",
                                          month_choice, "unspecified",
                                          GObject.ParamFlags.READWRITE)

            procedure.add_int_argument("day", "Day", "Publication day (use -1 if unknown)",
                                       -1, 31, -1,
                                       GObject.ParamFlags.READWRITE)

            procedure.add_string_argument("tags", "Tags", "Book tags", "",
                                          GObject.ParamFlags.READWRITE)
            format_choice = Gimp.Choice.new()
            format_choice.add("jpg", 0, "JPEG", "Export pages as JPEG images")
            format_choice.add("png", 1, "PNG", "Export pages as PNG images")
            format_choice.add("tiff", 2, "TIFF", "Export pages as TIFF images")
            format_choice.add("gif", 3, "GIF", "Export pages as GIF images")
            format_choice.add("bmp", 4, "BMP", "Export pages as BMP images")

            procedure.add_choice_argument("format",
                                          "Page format",
                                          "Choose the image format for comic book pages",
                                          format_choice,
                                          "jpg",
                                          GObject.ParamFlags.READWRITE)

        elif name == 'file-cbz-thumb':
            procedure = Gimp.ThumbnailProcedure.new(self, name,
                                                    Gimp.PDBProcType.PLUGIN,
                                                    thumbnail_cbz, None)
            procedure.set_documentation('loads a thumbnail from a Comic Book Archive (.cbz) file',
                                        'loads a thumbnail from a Comic Book Archive (.cbz) file',
                                        name)

            procedure.set_attribution('Krish Patel, Dymon West, Robert Whittle, Jill McCauley',
                                      'Krish Patel, Dymon West, Robert Whittle, Jill McCauley',
                                      '2024 - 2026')


        elif name == 'file-cbt-thumb':
            procedure = Gimp.ThumbnailProcedure.new(self, name,
                                                    Gimp.PDBProcType.PLUGIN,
                                                    thumbnail_cbt, None)
            procedure.set_documentation('loads a thumbnail from a Comic Book Archive (.cbt) file',
                                        'loads a thumbnail from a Comic Book Archive (.cbt) file',
                                        name)

            procedure.set_attribution('Krish Patel, Dymon West, Robert Whittle, Jill McCauley',
                                      'Krish Patel, Dymon West, Robert Whittle, Jill McCauley',
                                      '2024 - 2026')

        return procedure



Gimp.main(FileComicBookArchive.__gtype__, sys.argv)