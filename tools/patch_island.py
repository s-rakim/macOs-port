"""Writes the island's source with its Windhawk-only wording changed for the
standalone app (Mac Island & Dock's own dock and Settings). The mod's source
in src/island stays as caliberda published it.
Usage: python patch_island.py <mod.wh.cpp> <out.cpp>
"""
import sys

# (old, new): each old text must be found exactly once.
PATCHES = [
    (
        '''            return Tr(L"The dock is set up in Windhawk",
                      L"A dock é configurada no Windhawk");''',
        '''            return Tr(L"The dock is set up in Mac Island & Dock Settings",
                      L"A dock é configurada nas Configurações do Mac Island & Dock");''',
    ),
    (
        '''            add(L"The dock is optional: it takes the taskbar's place, and "
                L"it's chosen in Windhawk",
                L"A dock é opcional: ela fica no lugar da barra de tarefas, e "
                L"é escolhida no Windhawk");''',
        '''            add(L"The dock takes the taskbar's place; its own settings are in "
                L"Mac Island & Dock Settings (Start menu)",
                L"A dock fica no lugar da barra de tarefas; as configurações dela "
                L"estão nas Configurações do Mac Island & Dock (menu Iniciar)");''',
    ),
    (
        '''               Tr(L"It ended with an error (0x%08X). Turn the mod off and on "
                  L"in Windhawk to start it again.",
                  L"Ela terminou com um erro (0x%08X). Desligue e ligue o mod "
                  L"no Windhawk para iniciá-la de novo."),''',
        '''               Tr(L"It ended with an error (0x%08X). Start it again from "
                  L"Mac Island & Dock Settings, on the Mac Island page.",
                  L"Ela terminou com um erro (0x%08X). Inicie-a de novo nas "
                  L"Configurações do Mac Island & Dock, na página Mac Island."),''',
    ),
]


def main():
    source, out = sys.argv[1], sys.argv[2]
    text = open(source, encoding="utf-8").read()
    for old, new in PATCHES:
        count = text.count(old)
        if count != 1:
            sys.exit(f"patch_island: expected 1 match, found {count}: {old.strip()[:60]}")
        text = text.replace(old, new)
    # The "dock is chosen in Windhawk" line: one call, its English and
    # Portuguese split over lines (found by its start).
    start = text.index('            add(L"The dock is chosen in Windhawk, in this mod\'s settings: "')
    end = text.index("\");", start) + 3
    text = (text[:start]
            + '            add(L"The dock has its own settings: open Mac Island & Dock "\n'
            + '                L"Settings from the Start menu",\n'
            + '                L"A dock tem configurações próprias: abra as Configurações "\n'
            + '                L"do Mac Island & Dock no menu Iniciar");'
            + text[end:])
    # Rewritten only when it changes, so build.ps1 can skip the 2-minute compile.
    try:
        unchanged = open(out, encoding="utf-8", newline="\n").read() == text
    except OSError:
        unchanged = False
    if not unchanged:
        with open(out, "w", encoding="utf-8", newline="\n") as f:
            f.write(text)
    print(f"patched island source: {len(PATCHES) + 1} texts")


if __name__ == "__main__":
    main()
