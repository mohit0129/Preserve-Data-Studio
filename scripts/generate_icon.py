import os
import struct
import math

def generate_shield_icon_pixels(width, height):
    """Draws a modern blue/cyan security shield with a glowing golden core lock."""
    pixels = []
    cx = (width - 1) / 2.0
    cy = (height - 1) / 2.0
    radius = min(width, height) / 2.0
    
    for y in range(height):
        row = []
        for x in range(width):
            nx = (x - cx) / (radius * 0.95)
            ny = (cy - y) / (radius * 0.95)
            
            is_inside = False
            top_bound = 0.85 - 0.25 * (nx * nx)
            
            if ny <= top_bound and abs(nx) <= 0.88:
                if ny >= 0.0:
                    is_inside = True
                else:
                    t = -ny
                    allowed_w = 0.88 * (1.0 - t ** 1.3)
                    if abs(nx) <= allowed_w:
                        is_inside = True
            
            if not is_inside:
                row.append((0, 0, 0, 0))
            else:
                lock_dx = nx
                lock_dy = ny - 0.05
                lock_dist = math.sqrt(lock_dx * lock_dx + lock_dy * lock_dy)
                
                if lock_dist < 0.28:
                    if lock_dist < 0.12:
                        row.append((25, 35, 55, 255))
                    elif lock_dist < 0.22:
                        t_gold = (lock_dist - 0.12) / 0.10
                        r = int(255 - 20 * t_gold)
                        g = int(210 - 40 * t_gold)
                        b = int(40 - 20 * t_gold)
                        row.append((b, g, r, 255))
                    else:
                        row.append((70, 180, 240, 255))
                elif abs(nx) > 0.72 or (ny > top_bound - 0.15) or (ny < -0.65):
                    t_vert = (ny + 0.95) / 1.8
                    r = int(20 + 30 * t_vert)
                    g = int(120 + 110 * t_vert)
                    b = int(220 + 35 * t_vert)
                    row.append((b, g, r, 255))
                else:
                    t_vert = (ny + 0.95) / 1.8
                    r = int(12 + 25 * t_vert)
                    g = int(45 + 55 * t_vert)
                    b = int(110 + 110 * t_vert)
                    
                    diag = (nx + ny) * 0.5
                    if 0.1 < diag < 0.35:
                        r = min(255, r + 45)
                        g = min(255, g + 60)
                        b = min(255, g + 60)
                    row.append((b, g, r, 255))
        pixels.append(row)
    return pixels

def build_ico(sizes, output_path):
    os.makedirs(os.path.dirname(output_path), exist_ok=True)
    images_data = []
    
    for size in sizes:
        pixels = generate_shield_icon_pixels(size, size)
        biWidth = size
        biHeight = size * 2
        biPlanes = 1
        biBitCount = 32
        biCompression = 0
        biSizeImage = size * size * 4
        
        header = struct.pack('<IIIHHIIIIII', 40, biWidth, biHeight, biPlanes, biBitCount, biCompression, biSizeImage, 0, 0, 0, 0)
        
        pixel_bytes = bytearray()
        for row in pixels:
            for b, g, r, a in row:
                pixel_bytes.extend([b, g, r, a])
        
        row_and_bytes = ((size + 31) // 32) * 4
        and_mask_padded = bytearray(row_and_bytes * size)
        
        images_data.append((size, header + bytes(pixel_bytes) + bytes(and_mask_padded)))
    
    offset = 6 + 16 * len(images_data)
    ico_header = struct.pack('<HHH', 0, 1, len(images_data))
    entries = []
    
    for size, data in images_data:
        w = size if size < 256 else 0
        h = size if size < 256 else 0
        entry = struct.pack('<BBBBHHII', w, h, 0, 0, 1, 32, len(data), offset)
        entries.append(entry)
        offset += len(data)
    
    with open(output_path, 'wb') as f:
        f.write(ico_header)
        for e in entries:
            f.write(e)
        for _, data in images_data:
            f.write(data)
    print(f"Generated ICO at {output_path} with sizes: {sizes}")

if __name__ == '__main__':
    build_ico([16, 24, 32, 48, 64, 128], 'resources/app_icon.ico')
