"""Shared local frame for all data tools.
UTM zone 32N (EPSG:25832) grid, translated so the origin is near Schulstraße, Farchant.
Local x = Easting - E0 (east), local z = -(Northing - N0) (south is +z), y = elevation - Z_REF (m a.s.l.)."""
E0, N0, Z_REF = 658636.0, 5265972.0, 600.0
CELL = 1000.0          # pack grid: square cells centred on multiples of CELL
from pyproj import Transformer
_T = Transformer.from_crs(4326, 25832, always_xy=True)
_TI = Transformer.from_crs(25832, 4326, always_xy=True)

def latlon_to_local(lat, lon):
    e, n = _T.transform(lon, lat)
    return (round(e - E0, 2), round(-(n - N0), 2))

def local_to_latlon(x, z):
    lon, lat = _TI.transform(x + E0, N0 - z)
    return lat, lon

def cell_of(x, z):
    return (int((x + CELL / 2) // CELL), int((z + CELL / 2) // CELL))

def cell_id(i, j):
    return f"c{i}_{j}".replace('-', 'm')
