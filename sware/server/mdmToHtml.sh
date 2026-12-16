#!/usr/bin/env bash
set -e

# --- Konfiguration ---
OUT_DIR="Documentation/uml"

echo "1. Erzeuge PlatformIO compile_commands.json..."
pio run -t compiledb

echo "2. Bereinige Xtensa/GCC-Flags für Clang..."
sed -i -E 's/-freorder-blocks//g; s/-fstrict-volatile-bitfields//g; s/-fno-tree-switch-conversion//g; s/-m(fix-esp32-[a-zA-Z0-9_-]+|longcalls|disable-hardware-atomics|target-align|no-target-align)//g' compile_commands.json

echo "3. Generiere Mermaid-Diagramme mit clang-uml..."
mkdir -p "$OUT_DIR"
clang-uml -g mermaid --query-driver .

echo "4. Erstelle Übersicht (README.md) für GitHub..."
README_FILE="$OUT_DIR/README.md"
echo "# Architektur & UML-Diagramme (energyJunkies)" > "$README_FILE"
echo "" >> "$README_FILE"
echo "*Automatisch generiert am $(date '+%d.%m.%Y %H:%M')*" >> "$README_FILE"
echo "" >> "$README_FILE"

# Alle erzeugten .mmd-Dateien automatisch einsammeln und einbetten
MMD_FILES=()
for file in "$OUT_DIR"/*.mmd; do
    [ -e "$file" ] || continue
    filename=$(basename "$file")
    title="${filename%.mmd}"
    MMD_FILES+=("\"$filename\"")
    
    echo "## $title" >> "$README_FILE"
    echo '```mermaid' >> "\$README_FILE"
    cat "$file" >> "README_FILE"
    echo "" >> "\$README_FILE"
    echo '```' >> "$README_FILE"
    echo "" >> "$README_FILE"
done

echo "5. Erstelle lokale HTML-Vorschau (index.html)..."
# Kommagetrennte Liste der gefundenen Dateien für JavaScript bauen
JS_ARRAY=$(IFS=,; echo "${MMD_FILES[*]}")

cat << EOF > "$OUT_DIR/index.html"
<!DOCTYPE html>
<html lang="de">
<head>
  <meta charset="utf-8">
  <title>energyJunkies - UML Übersicht</title>
  <style>
    body { font-family: sans-serif; margin: 2rem; background: #f8f9fa; }
    .card { background: #fff; padding: 1.5rem; margin-bottom: 2rem; border-radius: 8px; box-shadow: 0 2px 4px rgba(0,0,0,0.1); overflow-x: auto; }
    h2 { margin-top: 0; color: #333; border-bottom: 1px solid #eee; padding-bottom: 0.5rem; }
  </style>
</head>
<body>
  <h1>energyJunkies – UML Diagramme</h1>
  <div id="diagrams"></div>
  <script type="module">
    import mermaid from 'https://jsdelivr.net';
    mermaid.initialize({ startOnLoad: false, maxTextSize: 100000 });
    const files = [${JS_ARRAY}];
    const container = document.getElementById('diagrams');
    for (const file of files) {
      const res = await fetch(file);
      const code = await res.text();
      const div = document.createElement('div');
      div.className = 'card';
      div.innerHTML = \`<h2>\${file}</h2><pre class="mermaid">\${code}</pre>\`;
      container.appendChild(div);
    }
    await mermaid.run();
  </script>
</body>
</html>
EOF

echo "Fertig! Alle Diagramme liegen unter: $OUT_DIR/"
