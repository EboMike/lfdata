"""Tests for shared UI constants and viewport geometry helpers."""

import pytest

from lfdata.ui.constants import (
    UI_MIN_MARGIN_PX,
    compute_fitted_rect,
    format_time_offset_ms,
    parse_time_offset_ms,
    resolve_config_resolution,
)
from lfdata.video.constants import DEFAULT_FRAME_HEIGHT, DEFAULT_FRAME_WIDTH


def test_compute_fitted_rect_portrait_in_landscape_container() -> None:
    x, y, w, h = compute_fitted_rect(
        container_width=640,
        container_height=360,
        content_width=1080,
        content_height=1920,
        margin_px=UI_MIN_MARGIN_PX,
    )
    assert x >= 8.0
    assert y >= 8.0
    assert 640.0 - (x + w) >= 8.0
    assert 360.0 - (y + h) >= 8.0
    assert w / h == pytest.approx(1080.0 / 1920.0)


def test_compute_fitted_rect_landscape_in_landscape_container() -> None:
    x, y, w, h = compute_fitted_rect(
        container_width=640,
        container_height=360,
        content_width=1920,
        content_height=1080,
        margin_px=UI_MIN_MARGIN_PX,
    )
    assert x >= 8.0
    assert y >= 8.0
    assert 640.0 - (x + w) >= 8.0
    assert 360.0 - (y + h) >= 8.0
    assert w / h == pytest.approx(1920.0 / 1080.0)


def test_compute_fitted_rect_invalid_content_dimensions() -> None:
    x, y, w, h = compute_fitted_rect(
        container_width=640,
        container_height=360,
        content_width=0,
        content_height=-10,
        margin_px=8,
    )
    assert x == pytest.approx(8.0)
    assert y == pytest.approx(8.0)
    assert w == pytest.approx(624.0)
    assert h == pytest.approx(344.0)


def test_resolve_config_resolution() -> None:
    assert resolve_config_resolution({'resolution': [1080, 1920]}) == (
        1080,
        1920,
    )
    assert resolve_config_resolution({'resolution': ('1280', '720')}) == (
        1280,
        720,
    )
    assert resolve_config_resolution({'resolution': [0, 1080]}) == (
        DEFAULT_FRAME_WIDTH,
        DEFAULT_FRAME_HEIGHT,
    )
    assert resolve_config_resolution({}) == (
        DEFAULT_FRAME_WIDTH,
        DEFAULT_FRAME_HEIGHT,
    )


def test_parse_time_offset_ms_valid() -> None:
    assert parse_time_offset_ms(raw_offset='00:00.000') == 0
    assert parse_time_offset_ms(raw_offset=' 01:23.456 ') == 83456
    assert parse_time_offset_ms(raw_offset='02:05.5') == 125500
    assert parse_time_offset_ms(raw_offset='00:45') == 45000
    assert parse_time_offset_ms(raw_offset='01:02:03.004') == 3723004


def test_parse_time_offset_ms_invalid() -> None:
    for bad in (
        '',
        '-00:05.000',
        '123',
        '00:60.000',
        '01:60:00.000',
        '00:10.1234',
        '00:10.abc',
        '00:10.1.2',
    ):
        with pytest.raises(ValueError):
            parse_time_offset_ms(raw_offset=bad)


def test_format_time_offset_ms() -> None:
    assert format_time_offset_ms(offset_ms=0) == '00:00.000'
    assert format_time_offset_ms(offset_ms=-50) == '00:00.000'
    assert format_time_offset_ms(offset_ms=83456) == '01:23.456'
    assert format_time_offset_ms(offset_ms=3723004) == '62:03.004'
