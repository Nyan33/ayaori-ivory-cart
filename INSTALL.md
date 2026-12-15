# Ivory Cart installation

1. Use a Windows x64 host with AyPlug 2 instrument support, AY_MEDIA_V2 media binding,
   and compatible Qt 6 Widgets if you want the editor. An older host which rejects
   media plug-ins cannot run this instrument. Check for host support before installing.
2. Extract the ZIP. Copy **IvoryCart.ayplug as a whole folder** to your external
   plug-in directory. Keep both DLLs, the manifest, editor metadata, and resources
   together. Do not copy just the DLL into a VST directory.
3. Rescan the directory. Add Ivory Cart to an instrument track and open its editor.
   Choose your own uncompressed .sf2 in the cartridge picker (or via your host if it
   handles bank selection). No bank is included.
4. Choose a program and play a MIDI note. Hold Space in the instrument window to
   preview A4. If a session is missing its bank, relink the original unmodified file.
   A bank with a different digest will not silently replace it.

The plug-in is not a standalone application. The matching source and license notices
are included in Source/. Keep that tree alongside IvoryCart.ayplug to rebuild from
the ZIP. Open Source/README.md for build steps and a test host.
