import re
import json

with open('brighton/brightonMini.c', 'r') as f:
    content = f.read()

# Extract #defines
defines = {}
for match in re.finditer(r'#define\s+([A-Za-z0-9_]+)\s+([0-9]+)', content):
    defines[match.group(1)] = int(match.group(2))
for match in re.finditer(r'#define\s+([A-Za-z0-9_]+)\s+\(([^)]+)\)', content):
    name = match.group(1)
    expr = match.group(2)
    # Simple substitution
    for k, v in defines.items():
        expr = re.sub(r'\b' + k + r'\b', str(v), expr)
    try:
        defines[name] = eval(expr)
    except:
        pass

# Extract the locations array
m = re.search(r'static brightonLocations locations\[.*?\]\s*=\s*\{(.*?)\};', content, re.DOTALL)
if not m:
    print("Could not find locations")
    exit(1)

loc_text = m.group(1)
loc_text = re.sub(r'/\*.*?\*/', '', loc_text, flags=re.DOTALL)
devices = []

for line in loc_text.split('\n'):
    line = line.strip()
    if not line or line.startswith('//'): continue
    if '{' in line and '}' in line:
        inner = re.search(r'\{(.*?)\}', line).group(1)
        parts = inner.split(',')
        if len(parts) >= 12:
            name = parts[0].strip().strip('"')
            device = parts[1].strip()
            x = parts[3].strip()
            y = parts[4].strip()
            width = parts[5].strip()
            height = parts[6].strip()
            from_v = parts[7].strip()
            to_v = parts[8].strip()
            def_v = parts[9].strip()
            image = parts[10].strip().strip('"')
            devices.append({
                'name': name,
                'device': device,
                'x': defines.get(x, x),
                'y': defines.get(y, y),
                'width': defines.get(width, width),
                'height': defines.get(height, height),
                'from': from_v,
                'to': to_v,
                'def': def_v,
                'image': image
            })

with open('mini_gui.json', 'w') as f:
    json.dump(devices, f, indent=2)

print("Extracted", len(devices), "devices")
