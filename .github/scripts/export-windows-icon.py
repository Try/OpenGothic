from pathlib import Path
import struct
import tempfile

from gi.repository import Gimp, Gio


SIZES = (16, 24, 32, 48, 256)
MODE = Gimp.RunMode.NONINTERACTIVE


def export_png(image, path):
    exporter = Gimp.get_pdb().lookup_procedure("file-png-export")
    config = exporter.create_config()
    config.set_property("run-mode", MODE)
    config.set_property("image", image)
    config.set_property("file", Gio.File.new_for_path(str(path)))
    config.set_property("format", "rgba8")
    if exporter.run(config).index(0) != Gimp.PDBStatusType.SUCCESS:
        raise RuntimeError(f"Could not export {path}")


def export_icon(xcf, png, ico):
    master = Gimp.file_load(MODE, Gio.File.new_for_path(str(xcf)))
    if master is None:
        raise RuntimeError(f"Could not open {xcf}")
    if master.get_width() != master.get_height() or master.get_width() < max(SIZES):
        raise ValueError("The icon source must be square and at least 256 px wide")

    png.parent.mkdir(parents=True, exist_ok=True)
    export_png(master, png)
    master.delete()

    composite = Gimp.file_load(MODE, Gio.File.new_for_path(str(png)))
    if composite is None:
        raise RuntimeError(f"Could not reopen {png}")
    if not Gimp.context_set_interpolation(Gimp.InterpolationType.NOHALO):
        raise RuntimeError("Could not set icon resampling")

    directory = bytearray(struct.pack("<HHH", 0, 1, len(SIZES)))
    offset = len(directory) + 16 * len(SIZES)
    frames = []
    with tempfile.TemporaryDirectory(dir=png.parent) as temporary:
        frame_path = Path(temporary) / "frame.png"
        width = composite.get_width()
        for size in SIZES:
            frame = Gimp.Image.new(width, width, Gimp.ImageBaseType.RGB)
            layer = Gimp.Layer.new_from_visible(composite, frame, "Icon")
            if not frame.insert_layer(layer, None, 0) or not frame.scale(size, size):
                raise RuntimeError(f"Could not prepare the {size} px icon frame")
            export_png(frame, frame_path)
            frame.delete()

            data = frame_path.read_bytes()
            # ICO represents a 256 px dimension with a zero byte.
            edge = size % 256
            directory.extend(struct.pack("<BBBBHHII", edge, edge, 0, 0, 1, 32, len(data), offset))
            frames.append(data)
            offset += len(data)

    composite.delete()
    ico.write_bytes(directory + b"".join(frames))
    print(f"Wrote {ico} from {png} with {', '.join(map(str, SIZES))} px frames")


if __name__ == "__main__":
    root = Path(__file__).resolve().parents[2]
    export_icon(root / "icon.xcf", root / "build" / "icon.png", root / "icon.ico")
