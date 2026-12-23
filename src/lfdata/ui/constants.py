"""Shared UI constants and viewport geometry helpers for lfdata_ui.

This module defines common visual styling constants (such as dark gray backdrop
colors and minimum margin spacing outside the renderable output area) as well
as helper functions to fit renderable aspect-ratio rectangles inside panels.

Usage example:
    from lfdata.ui.constants import UI_MIN_MARGIN_PX, compute_fitted_rect

    x, y, w, h = compute_fitted_rect(
        container_width=640,
        container_height=360,
        content_width=1080,
        content_height=1920,
        margin_px=UI_MIN_MARGIN_PX,
    )
"""

from lfdata.video.constants import DEFAULT_FRAME_HEIGHT, DEFAULT_FRAME_WIDTH

__all__ = [
    'UI_MIN_MARGIN_PX',
    'UI_OUTSIDE_BG_HEX',
    'UI_OUTSIDE_BG_RGB',
    'UI_PREVIEW_RENDER_BG_RGBA',
    'UI_PREVIEW_TEXT_HEX',
    'UI_RENDER_AREA_BG_HEX',
    'UI_RENDER_AREA_BORDER_HEX',
    'compute_fitted_rect',
    'resolve_config_resolution',
]

UI_OUTSIDE_BG_HEX: str = '#383838'
UI_OUTSIDE_BG_RGB: tuple[int, int, int] = (56, 56, 56)
UI_RENDER_AREA_BG_HEX: str = '#1e1e1e'
UI_RENDER_AREA_BORDER_HEX: str = '#555555'
UI_PREVIEW_RENDER_BG_RGBA: tuple[int, int, int, int] = (0, 0, 0, 255)
UI_PREVIEW_TEXT_HEX: str = '#ffffff'
UI_MIN_MARGIN_PX: int = 8


def compute_fitted_rect(
    container_width: int | float,
    container_height: int | float,
    content_width: int | float,
    content_height: int | float,
    margin_px: int = UI_MIN_MARGIN_PX,
) -> tuple[float, float, float, float]:
    """Compute a centered aspect-preserving rectangle inside a container.

    Leaves at least margin_px pixels around every side when the container is
    large enough to accommodate twice the margin plus one pixel.

    Args:
        container_width: Total available container width in pixels.
        container_height: Total available container height in pixels.
        content_width: Logical width of the renderable area.
        content_height: Logical height of the renderable area.
        margin_px: Minimum padding in pixels on each side.

    Returns:
        Tuple of (offset_x, offset_y, fitted_width, fitted_height).
    """
    margin = max(0.0, float(margin_px))
    avail_w = max(1.0, float(container_width) - 2.0 * margin)
    avail_h = max(1.0, float(container_height) - 2.0 * margin)

    if content_width <= 0 or content_height <= 0:
        offset_x = (float(container_width) - avail_w) / 2.0
        offset_y = (float(container_height) - avail_h) / 2.0
        return offset_x, offset_y, avail_w, avail_h

    ratio = min(
        avail_w / float(content_width),
        avail_h / float(content_height),
    )
    fitted_w = min(avail_w, max(1.0, float(content_width) * ratio))
    fitted_h = min(avail_h, max(1.0, float(content_height) * ratio))
    offset_x = (float(container_width) - fitted_w) / 2.0
    offset_y = (float(container_height) - fitted_h) / 2.0
    return offset_x, offset_y, fitted_w, fitted_h


def resolve_config_resolution(config: dict[str, object]) -> tuple[int, int]:
    """Extract a valid (width, height) resolution pair from UI configuration.

    Args:
        config: UI configuration dictionary.

    Returns:
        Positive (width, height) resolution tuple, falling back to defaults.
    """
    raw = config.get('resolution')
    if isinstance(raw, (list, tuple)) and len(raw) >= 2:
        try:
            width = int(raw[0])
            height = int(raw[1])
            if width > 0 and height > 0:
                return width, height
        except (TypeError, ValueError):
            pass
    return DEFAULT_FRAME_WIDTH, DEFAULT_FRAME_HEIGHT
