from lfdata.video.element import (
    LFMomentumData,
    LFMomentumPoint,
    UIElement,
    UIElementStyle,
)


def test_ui_element_style_defaults() -> None:
    style = UIElementStyle()
    assert style.font == 'GoogleSans-Bold'
    assert style.style == 'normal'
    assert style.size == 20
    assert style.color == '#ffffffff'
    assert style.background_color == '#00000000'


def test_ui_element_initialization() -> None:
    element = UIElement(
        element_type='text',
        position='top left',
        text='Score: 100',
        safe_ms=1000,
        resettable_ms=2000,
        visible_start_ms=5000,
        visible_end_ms=15000,
        fade_in_ms=1000,
        fade_out_ms=2000,
        formatted_text='{{ score }}',
    )
    assert element.element_type == 'text'
    assert element.position == 'top left'
    assert element.text == 'Score: 100'
    assert element.safe_ms == 1000
    assert element.resettable_ms == 2000
    assert element.style.font == 'GoogleSans-Bold'
    assert element.visible_start_ms == 5000
    assert element.visible_end_ms == 15000
    assert element.fade_in_ms == 1000
    assert element.fade_out_ms == 2000
    assert element.formatted_text == '{{ score }}'


def test_ui_element_visibility_defaults() -> None:
    element = UIElement(element_type='text')
    assert element.visible_start_ms == 0
    assert element.visible_end_ms == 0
    assert element.fade_in_ms == 0
    assert element.fade_out_ms == 0
    assert element.formatted_text is None
    assert element.text_segments is None


def test_ui_element_text_segments() -> None:
    segments = [('1', '#ff0000'), (' : ', None), ('3', '#0000ff')]
    element = UIElement(
        element_type='text',
        text='1 : 3',
        text_segments=segments,
    )
    assert element.text == '1 : 3'
    assert element.text_segments == segments


def test_momentum_dataclasses() -> None:
    pts = [
        LFMomentumPoint(time_ms=0, score_diff=0),
        LFMomentumPoint(time_ms=5000, score_diff=1200),
        LFMomentumPoint(time_ms=10000, score_diff=-800),
    ]
    data = LFMomentumData(
        history=pts,
        max_abs_diff=1200,
        elapsed_ms=7500,
        total_game_ms=10000,
        team1_color_rgb='#ff5000',
        team2_color_rgb='#00ff00',
        scale='logarithmic',
    )
    el = UIElement(
        element_type='team_score_momentum',
        x=0.2,
        y=0.8,
        extents=[0.5, 0.1],
        momentum_data=data,
    )
    assert el.momentum_data is data
    assert el.momentum_data.max_abs_diff == 1200
    assert el.momentum_data.elapsed_ms == 7500
    assert el.momentum_data.total_game_ms == 10000
    assert el.momentum_data.team1_color_rgb == '#ff5000'
    assert el.momentum_data.team2_color_rgb == '#00ff00'
    assert el.momentum_data.scale == 'logarithmic'
    assert len(el.momentum_data.history) == 3
