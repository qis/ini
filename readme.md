# INI
A small, opinionated C++23 INI library for user-edited settings.

* Sections, entries, and a root section.
* Case-insensitive lookup with lowercase storage.
* Comments and descriptions preserved when possible.
* Tolerant loading with UTF-8 validation and malformed-line skipping.
* Configurable UTF-8 BOM and CRLF output.

## Requirements
* [utf8proc](https://github.com/JuliaStrings/utf8proc)
* C++23 compiler (tested on GCC 15, LLVM 23 and VS2026)

## Usage
The simplest way to use this library is to copy [lib/ini.hpp](lib/ini.hpp)
and [lib/ini.cpp](lib/ini.cpp) into your project and link against utf8proc.
No build-system integration or module support is required.

For module-based use this library provides [lib/ini.ccm](lib/ini.ccm).

This library can also be installed as a CMake package, which requires:

* CMake 4.5 or newer
* Ninja 1.11 or newer
* Compiler with C++ module support
* Standard library with `import std` support

This path assumes you are already comfortable with configuring, building,
and installing CMake projects. The default build also includes a CLI and
tests that use `import std`, so disable those options if necessary:

* `-DINI_BUILD_TOOLS=OFF`
* `-DINI_BUILD_TESTS=OFF`

Installation exports the `ini::ini` target through `find_package(ini CONFIG)`.

```cpp
#include "ini.hpp" // or `import ini;`

int main() {
  ini::config config;
  if (const std::error_code ec = config.load("config.ini")) {
    // Handle std::errc::value_too_large by using your defaults.
    // Handle open/read file errors.
  }

  auto video = config["video"];
  video["width"].set(1920);
  video["fullscreen"].set(false);

  const auto width = video["width"].get(0);
  const auto fullscreen = video["fullscreen"].get(false);

  if (const std::error_code ec = config.save("config.ini")) {
    // Handle std::errc::value_too_large by saving the file
    // without comments or generating it from scratch.
    // Handle open/write file errors.
  }
}
```

Using [res/test.ini](res/test.ini) as a malformed input file:

<details>
<summary><b>View</b></summary>

```ini
﻿ ; Comments are trimmed,
#  but not after `;` or `#`.

# Removed: This comment is not attached to the start
# Removed: of the file, a section header, or an entry.

# An entry is a `name=value` pair.
# Any comment lines before an entry form its description.
 root  =  yes   # Entries are trimmed and formatted.
# Removed: Comment lines are preserved only if they are at the
# Removed: start of the file or precede a section header or entry.

[general]
# Removed: A description containing
# Removed: invalid UTF-8 (�) is removed
# Removed: in its entirety.
name=first value  ; Removed: In-line comments containing invalid UTF-8 (�) are also removed.

[text] ; Section order is preserved.
empty= ; Empty values are allowed.

[audio]  ; A non-empty section is followed by an empty line.
[video]  ; Consecutive empty sections are not separated.

# Section names are trimmed and ASCII letters are folded to lowercase.
[ General ]  ; Sections with the same sanitized name are merged.

type=off  ; Empty lines between entries are removed.

volume=9  ; Entry order is preserved.

# The first valid description wins.
# A described entry is preceded and followed by empty lines.
name=second value  ; The last valid entry value wins.

# Removed: `[general]` already has a valid description.
[general]  ; Removed: `[general]` already has a valid in-line comment.

# Removed: `name` already has a valid description.
name=last value  ; Removed: `name` already has a valid in-line comment.

[very long section name]  ; In-line comments are aligned across
one=1.       ; all lines in the same block.
two=2.0
cjk=统一码   ; Double-width CJK characters are aligned using two columns.
combining=3́  ; Zero-width combining characters are aligned using zero columns.

[text]
Removed: Does not start with `[`, `#`, `;` or contain an equal sign.
Removed: # This line contains `=`, but only after `#` or `;`.
equals=a=b ; Equal signs in values are allowed.

# Removed: A leading `[` makes the line an invalid section header;
# Removed: its contents and comments are skipped.
[ignored=true          ; Removed: Part of an invalid section.
#                      ; Removed: Part of an invalid section.
 ignored=true          ; Removed: Part of an invalid section.
[un[supported]]        ; Removed: Section names cannot contain brackets.
[ ]                    ; Removed: Anonymous sections are not allowed.
[invalid UTF-8 (�)]    ; Removed: Section names must be valid UTF-8.
invalid UTF-8 (�) =    ; Removed: Entry names must be valid UTF-8.
key=invalid UTF-8 (�)  ; Removed: Values must be valid UTF-8.

# A valid section header resumes parsing; its description is preserved.
[Ж: restored=false]  ; Section names may contain `=` and non-ASCII characters.
:Ж: bracket[0]=true  ; Entry names may contain internal `[`, `]` and non-ASCII characters.

# Empty comment lines in a description are preserved.
#
# Empty in-line comments are removed.
preserved=true  ;

#
#
cleanup=false ;

# A completely empty description is removed.
cleanup=true  ; An empty in-line comment is removed.
```

</details>

![Formatted](res/test.png)

## License
This project is dual-licensed.
You may choose either the public-domain dedication or the ISC license.
See [license.txt](license.txt) for both texts.
