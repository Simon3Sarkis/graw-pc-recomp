tools/make_release_linux.sh makes the AppImage by putting the AppImage project's type-2 runtime
(runtime-x86_64, from https://github.com/AppImage/type2-runtime/releases, MIT licence) in front of a
SquashFS of the release folder. The runtime is not kept in this repo: put the file here as
runtime-x86_64 before running the script (git ignores it).
