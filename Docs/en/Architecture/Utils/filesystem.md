# `FileSystem` documentation

## Description
`FileSystem` is a singleton for working with the file system. It provides information about files and folders and can copy, delete, create and move them. It also contains helper methods for path handling.

## Macro
- **o2FileSystem** — global access point to the single `FileSystem` instance.

## Constructor and destructor
- **FileSystem(RefCounter\* refCounter)** — initialization.
- **~FileSystem()** — releases resources.

## Platform-specific methods
- **GetAssetManager()** *(Android)* — returns `AAssetManager`.
- **GetBundlePath()** *(iOS/Mac)* — returns the bundle path.

## Main methods
- **GetFolderInfo(path)** — returns information about a folder and the files inside it.
- **GetFileInfo(path)** — returns information about a file: its size and modification date; a folder has its date and zero size, a missing path is `invalid_file` with zero size.
- **SetFileEditDate(path, time)** — sets the file modification time.
- **FileCopy(source, dest)** — copies a file.
- **FileDelete(file)** — deletes a file.
- **FileMove(source, dest)** — moves a file.
- **FolderCreate(path, recursive)** — creates a folder (recursively if needed).
- **FolderCopy(from, to)** — copies a folder.
- **FolderRemove(path, recursive)** — removes a folder (recursively if needed).
- **Rename(old, newPath)** — renames a file or folder.
- **IsFolderExist(path)** — checks whether a folder exists.
- **IsFileExist(path)** — checks whether a file exists.
- **ExtractPathStr(path)** — returns the path without the file name.
- **GetFileExtension(filePath)** — returns the file extension.
- **GetFileNameWithoutExtension(filePath)** — file name without extension.
- **GetPathWithoutDirectories(path)** — returns the folder/file name without parent directories.
- **GetParentPath(path)** — returns the path to the parent directory.
- **ReadFile(path)** — reads file contents.
- **GetPathRelativeToPath(from, to)** — builds a relative path.
- **CanonicalizePath(path)** — simplifies a path, removing `.` and `..`.
- **WriteFile(path, data)** — writes a string to a file.

## Read redirects
A file read by one path may live elsewhere: the o2libs `Packs` module mounts downloaded content this way, so asset paths never change.
- **SetReadRedirects(owner, map)** (static) — sets the redirects of an owner: path as it is read → the real path; an empty target makes the file missing. Replaces what the owner had; owners are merged.
- **ClearReadRedirects(owner)** (static) — removes the owner's redirects.
- **FindReadRedirect(path, target)** / **GetReadPath(path)** (static) — the redirect of a path; `GetReadPath` returns the path itself when there is none.
- `InFile` (so `ReadFile` and the asset loading), `IsFileExist` and `GetFileInfo` follow them; writing does not. Thread-safe; a game with no redirects pays one atomic load per open.

## Internal fields
- **mLog** — log stream for file system operations.
