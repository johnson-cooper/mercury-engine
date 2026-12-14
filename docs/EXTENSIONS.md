# Extensions

An extension adds things to the editor without rebuilding it:

- **commands** in the **Extensions** menu,
- **importers** for file types the editor does not read, and
- **after-export steps** that run when a game has been written.

Each one is an ordinary program (a C file the editor compiles itself, a script, a tool you
built, anything) that the editor runs. It reads and writes files; what it prints appears in the Console. Nothing is loaded into
the editor itself, so a broken extension cannot crash it, and nothing an extension does runs on
the PlayStation 2. Code for the game belongs in `scripts/` ([GAMEPLAY.md](GAMEPLAY.md)).

## Safety

An extension runs with your permissions and can do anything you can. So:

- **Every extension starts disabled**, including one inside a project you downloaded.
  **Extensions > Manage extensions...** shows the exact command lines before you enable it.
- Approval covers the extension's folder **as it is**: change, add or remove any file and it is
  turned off until you look at it and enable it again. It does not cover programs or project
  files that a command line points to outside that folder.
- Programs are started directly, **without a shell**, so file names cannot turn into commands.
  Batch files (`.bat`, `.cmd`) are refused, because Windows would run them through a shell.

A project's `scripts/*.c` are different: **Play** compiles and runs them as native code inside
the editor. Open only projects whose scripts you trust.

## Where extensions live

| Location | Used by |
|---|---|
| `<project>/extensions/<folder>/` | that project; travels with it in version control |
| `<settings>/extensions/<folder>/` | every project of yours |

`<settings>` is the folder **Help > Open the log folder** shows. The environment variable
`MERCURY_SETTINGS` chooses another one. Which extensions you enabled is stored there, never in
the project.

## A first extension

Make `extensions/hello/extension.json` in your project:

```json
{
  "api": 1,
  "name": "Hello",
  "version": "1.0",
  "commands": [
    { "title": "Say hello", "run": ["{extension}/hello.c", "{scene}"] }
  ]
}
```

and `extensions/hello/hello.c`:

```c
#include <stdio.h>

int main(int argc, char **argv)
{
    printf("Hello from %s\n", argc > 1 ? argv[1] : "nowhere");
    return 0;
}
```

Press **Reload** in the Extensions window, enable it, then choose **Extensions > Say hello**.

## Programs written in C

When a `run` list starts with a `.c` file of the extension, the editor compiles it with the
same compiler Play uses and then runs the result, so whoever uses the extension installs
nothing. It is one `.c` file, with any headers in the extension's folder; what is built goes
into the project's `.build/`.

On Windows, `main` receives its arguments, and `fopen` takes file names, in the system's code
page, which cannot express every folder name. The samples' `args.h` shows how to take them as
UTF-8 instead; copy it into your extension.

## Programs in other languages

Name the interpreter first, such as `["{python}", "-B", "{extension}/tool.py"]`. Whoever uses
the extension must have it installed. `-B` stops Python writing `__pycache__` into the folder,
which would count as a change and turn the extension off.

## `extension.json`

| Key | Meaning |
|---|---|
| `api` | Required. `1`. A larger number means the extension needs a newer editor. |
| `name` | Required, up to 64 characters. |
| `version`, `description` | Optional, shown in the Extensions window. |
| `commands` | List of `{"title", "run"}`. |
| `importers` | List of `{"extensions", "produces", "run"}`. |
| `afterExport` | List of command lines, each a list like `run`. |

`run` is a list: the program first, then each argument separately. The program is found on
`PATH` unless it has a folder; it starts in the extension's folder. A program ending in `.c`
is compiled first (above).

| Placeholder | Becomes |
|---|---|
| `{extension}` | the extension's folder |
| `{project}` | the project folder |
| `{scene}` | the open scene's file |
| `{entity}` | the selected entity's id, or nothing |
| `{input}` | importers: the file being imported |
| `{output}` | importers: the file to write. After export: the exported folder or ISO |
| `{python}` | `$MERCURY_PYTHON`, else `python` on Windows and `python3` elsewhere |

Exit with code 0 for success; anything else is reported as a failure.

### Commands

The editor saves the scene, then runs the program; only one extension program runs at a time,
and **Extensions > Cancel running program** stops it. When it ends, assets are scanned again, and
the open scene is reloaded if its file changed (which clears undo history). If you edited the
scene while the program ran, your version is kept and the editor warns you.

### Importers

`extensions` lists file types such as `".ppm"`; types the editor already imports cannot be
claimed. `produces` is the type written: `.png`, `.bmp`, `.tga`, `.jpg`, `.obj`, `.gltf`,
`.glb` or `.wav`. Drag a matching file onto the editor: the program writes `{output}`, which is
then imported like any other asset. Importing is not repeated automatically when the original
changes.

### After export

Runs after **Export game folder** or **Export ISO image** succeeds, including from the command
line (`--export`).

## Editing project files

Scenes, prefabs and `project.p2proj` are JSON. Keep `format` and `version`, keep every `id`
unique, and write the whole file (ideally to a temporary file that you then rename over it).
The editor validates what it reads and reports what it does not accept.

## Limits

The manifest may be 64 KiB; the folder 512 files and 32 MiB, without symbolic links; 32 entries
in each list and 64 arguments per command line.

## Samples

In `samples/extensions/`; copy a folder into your project's `extensions/`.

| Folder | Shows |
|---|---|
| `scene-report` | a command that reads the scene, and an after-export step that writes checksums |
| `ppm-import` | an importer that converts a format |
