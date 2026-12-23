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
    'DEFAULT_VIDEO_OFFSET_STR',
    'UI_MIN_MARGIN_PX',
    'UI_OUTSIDE_BG_HEX',
    'UI_OUTSIDE_BG_RGB',
    'UI_PREVIEW_RENDER_BG_RGBA',
    'UI_PREVIEW_TEXT_HEX',
    'UI_RENDER_AREA_BG_HEX',
    'UI_RENDER_AREA_BORDER_HEX',
    'compute_fitted_rect',
    'format_time_offset_ms',
    'parse_time_offset_ms',
    'resolve_config_resolution',
]

DEFAULT_VIDEO_OFFSET_STR: str = '00:00.000'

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


def parse_time_offset_ms(raw_offset: str) -> int:
    """Parse a MM:SS.mmm (or HH:MM:SS.mmm) time offset string into milliseconds.

    Args:
        raw_offset: Time offset string such as '00:00.000' or '01:23.450'.

    Returns:
        Non-negative offset in milliseconds.

    Raises:
        ValueError: If the format or field ranges are invalid.
    """
    cleaned = raw_offset.strip()
    if not cleaned or cleaned.startswith('-'):
        raise ValueError(
            f'Invalid time offset {raw_offset!r}. Expected MM:SS.mmm.'
        )

    parts = cleaned.split(':')
    if len(parts) == 2:
        hours = 0
        minutes_str, seconds_str = parts
    elif len(parts) == 3:
        hours_str, minutes_str, seconds_str = parts
        hours = int(hours_str)
    else:
        raise ValueError(
            f'Invalid time offset {raw_offset!r}. Expected MM:SS.mmm.'
        )

    minutes = int(minutes_str)
    if hours < 0 or minutes < 0 or (len(parts) == 3 and minutes >= 60):
        raise ValueError(
            f'Invalid minutes/hours in time offset {raw_offset!r}.'
        )

    sec_parts = seconds_str.split('.')
    if len(sec_parts) == 1:
        seconds = int(sec_parts[0])
        ms = 0
    elif len(sec_parts) == 2:
        frac = sec_parts[1]
        if not frac.isdigit() or len(frac) > 3:
            raise ValueError(
                f'Invalid milliseconds in time offset {raw_offset!r}.'
            )
        seconds = int(sec_parts[0])
        ms = int(frac.ljust(3, '0'))
    else:
        raise ValueError(f'Invalid seconds in time offset {raw_offset!r}.')

    if seconds < 0 or seconds >= 60:
        raise ValueError(f'Seconds must be between 0 and 59 in {raw_offset!r}.')

    return (hours * 3600 + minutes * 60 + seconds) * 1000 + ms


def format_time_offset_ms(offset_ms: int) -> str:
    """Format a millisecond offset into a MM:SS.mmm string.

    Args:
        offset_ms: Offset in milliseconds (clamped to >= 0).

    Returns:
        Formatted string in MM:SS.mmm notation.
    """
    clamped = max(0, int(offset_ms))
    total_seconds, ms = divmod(clamped, 1000)
    minutes, seconds = divmod(total_seconds, 60)
    return f'{minutes:02d}:{seconds:02d}.{ms:03d}'
