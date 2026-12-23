import subprocess
from pathlib import Path
from unittest.mock import patch

import pytest

from lfdata.video.hud_merger import (
    HudMergeOptions,
    HudMerger,
    VideoMetadata,
)


def test_video_metadata_initialization():
    meta = VideoMetadata(
        width=1920,
        height=1080,
        duration_ms=60000,
        has_audio=True,
    )
    assert meta.width == 1920
    assert meta.height == 1080
    assert meta.duration_ms == 60000
    assert meta.has_audio is True


def test_hud_merge_options_defaults():
    options = HudMergeOptions(
        gopro_path=Path('gopro.mp4'),
        hud_path=Path('hud.mp4'),
        hud_alpha_path=Path('alpha.mp4'),
        output_path=Path('out.mp4'),
    )
    assert options.fade_duration_ms == 5000
    assert options.crf == 18
    assert options.preset == 'medium'
    assert options.overwrite is True
    assert options.lut_path is None


def test_hud_merge_options_custom_lut():
    options = HudMergeOptions(
        gopro_path=Path('gopro.mp4'),
        hud_path=Path('hud.mp4'),
        hud_alpha_path=Path('alpha.mp4'),
        output_path=Path('out.mp4'),
        lut_path=Path('luts/grade.cube'),
    )
    assert options.lut_path == Path('luts/grade.cube')


def test_escape_filter_path():
    merger = HudMerger()
    escaped = merger._escape_filter_path(path=Path("color:lut's/test.cube"))
    assert r'\:' in escaped
    assert r'\'' in escaped


def test_probe_video_file_not_found():
    merger = HudMerger()
    with pytest.raises(FileNotFoundError):
        merger.probe_video(file_path=Path('non_existent_file.mp4'))


def test_probe_video_ffprobe_error():
    merger = HudMerger()
    with (
        patch('pathlib.Path.exists', return_value=True),
        patch('subprocess.run', side_effect=FileNotFoundError('No ffprobe')),
    ):
        with pytest.raises(RuntimeError, match='Failed to probe video file'):
            merger.probe_video(file_path=Path('test.mp4'))


def test_parse_probe_json_valid_video_and_audio():
    raw_json = """
    {
        "streams": [
            {
                "codec_type": "video",
                "width": 3840,
                "height": 2160,
                "duration": "125.500"
            },
            {
                "codec_type": "audio",
                "duration": "125.500"
            }
        ],
        "format": {
            "duration": "125.500"
        }
    }
    """
    merger = HudMerger()
    meta = merger._parse_probe_json(raw_json=raw_json)
    assert meta.width == 3840
    assert meta.height == 2160
    assert meta.duration_ms == 125500
    assert meta.has_audio is True


def test_parse_probe_json_fallback_format_duration_and_no_audio():
    raw_json = """
    {
        "streams": [
            {
                "codec_type": "video",
                "width": 1920,
                "height": 1080,
                "duration": "N/A"
            }
        ],
        "format": {
            "duration": "45.25"
        }
    }
    """
    merger = HudMerger()
    meta = merger._parse_probe_json(raw_json=raw_json)
    assert meta.width == 1920
    assert meta.height == 1080
    assert meta.duration_ms == 45250
    assert meta.has_audio is False


def test_parse_probe_json_invalid_json():
    merger = HudMerger()
    with pytest.raises(RuntimeError, match='Invalid ffprobe JSON output'):
        merger._parse_probe_json(raw_json='invalid json')


def test_parse_probe_json_no_video_stream():
    raw_json = """
    {
        "streams": [
            {
                "codec_type": "audio"
            }
        ]
    }
    """
    merger = HudMerger()
    with pytest.raises(RuntimeError, match='No video stream found'):
        merger._parse_probe_json(raw_json=raw_json)


def test_extract_duration_ms_missing_and_invalid():
    merger = HudMerger()
    # Missing duration
    assert (
        merger._extract_duration_ms(
            stream_info={},
            format_info={},
        )
        == 0
    )
    # Invalid duration string
    assert (
        merger._extract_duration_ms(
            stream_info={'duration': 'invalid'},
            format_info={},
        )
        == 0
    )


def test_calculate_sync_parameters_gopro_shorter():
    merger = HudMerger()
    final_ms, fade_dur_ms, fade_st_ms = merger.calculate_sync_parameters(
        gopro_duration_ms=60000,
        hud_duration_ms=80000,
        requested_fade_duration_ms=5000,
    )
    assert final_ms == 80000
    assert fade_dur_ms == 5000
    assert fade_st_ms == 55000


def test_calculate_sync_parameters_gopro_longer():
    merger = HudMerger()
    final_ms, fade_dur_ms, fade_st_ms = merger.calculate_sync_parameters(
        gopro_duration_ms=100000,
        hud_duration_ms=75000,
        requested_fade_duration_ms=5000,
    )
    assert final_ms == 75000
    assert fade_dur_ms == 5000
    assert fade_st_ms == 70000


def test_calculate_sync_parameters_short_video():
    merger = HudMerger()
    final_ms, fade_dur_ms, fade_st_ms = merger.calculate_sync_parameters(
        gopro_duration_ms=3000,
        hud_duration_ms=10000,
        requested_fade_duration_ms=5000,
    )
    assert final_ms == 10000
    assert fade_dur_ms == 3000
    assert fade_st_ms == 0


def test_build_filter_complex_same_resolution_no_audio():
    merger = HudMerger()
    gopro = VideoMetadata(
        width=1920,
        height=1080,
        duration_ms=50000,
        has_audio=False,
    )
    hud = VideoMetadata(
        width=1920,
        height=1080,
        duration_ms=50000,
        has_audio=False,
    )

    filter_str = merger.build_filter_complex(
        gopro_meta=gopro,
        hud_meta=hud,
        final_duration_ms=50000,
        fade_duration_ms=5000,
        fade_start_ms=45000,
    )

    assert (
        '[0:v]trim=duration=50.000,fade=t=out:st=45.000:d=5.000[gopro_v]'
        in filter_str
    )
    assert 'tpad' not in filter_str
    assert '[1:v][2:v]alphamerge[ovr]' in filter_str
    assert '[gopro_v][ovr]overlay=shortest=0[merged_v]' in filter_str
    assert '[merged_v]trim=duration=50.000[outv]' in filter_str
    assert 'afade' not in filter_str


def test_build_filter_complex_gopro_shorter_with_tpad_and_audio():
    merger = HudMerger()
    gopro = VideoMetadata(
        width=1920,
        height=1080,
        duration_ms=60000,
        has_audio=True,
    )
    hud = VideoMetadata(
        width=1920,
        height=1080,
        duration_ms=80000,
        has_audio=False,
    )

    filter_str = merger.build_filter_complex(
        gopro_meta=gopro,
        hud_meta=hud,
        final_duration_ms=80000,
        fade_duration_ms=5000,
        fade_start_ms=55000,
    )

    assert (
        'trim=duration=60.000,fade=t=out:st=55.000:d=5.000,'
        'tpad=stop_mode=add:color=black:stop_duration=20.000[gopro_v]'
        in filter_str
    )
    assert '[merged_v]trim=duration=80.000[outv]' in filter_str
    assert (
        '[0:a]atrim=duration=60.000,afade=t=out:st=55.000:d=5.000[outa]'
        in filter_str
    )


def test_build_filter_complex_different_resolution_with_audio():
    merger = HudMerger()
    gopro = VideoMetadata(
        width=3840,
        height=2160,
        duration_ms=60000,
        has_audio=True,
    )
    hud = VideoMetadata(
        width=1920,
        height=1080,
        duration_ms=60000,
        has_audio=False,
    )

    filter_str = merger.build_filter_complex(
        gopro_meta=gopro,
        hud_meta=hud,
        final_duration_ms=60000,
        fade_duration_ms=5000,
        fade_start_ms=55000,
    )

    assert '[1:v]scale=3840:2160:flags=lanczos[hud_sc]' in filter_str
    assert '[2:v]scale=3840:2160:flags=lanczos[alpha_sc]' in filter_str
    assert '[hud_sc][alpha_sc]alphamerge[ovr]' in filter_str
    assert (
        '[0:a]atrim=duration=60.000,afade=t=out:st=55.000:d=5.000[outa]'
        in filter_str
    )


def test_build_ffmpeg_command():
    merger = HudMerger(ffprobe_bin='ffprobe_custom', ffmpeg_bin='ffmpeg_custom')
    options = HudMergeOptions(
        gopro_path=Path('gopro.mp4'),
        hud_path=Path('hud.mp4'),
        hud_alpha_path=Path('alpha.mp4'),
        output_path=Path('out.mp4'),
        fade_duration_ms=4000,
        crf=20,
        preset='fast',
        overwrite=False,
    )
    gopro = VideoMetadata(
        width=1920,
        height=1080,
        duration_ms=40000,
        has_audio=True,
    )
    hud = VideoMetadata(
        width=1920,
        height=1080,
        duration_ms=50000,
        has_audio=False,
    )

    cmd = merger.build_ffmpeg_command(
        options=options,
        gopro_meta=gopro,
        hud_meta=hud,
    )

    assert cmd[0] == 'ffmpeg_custom'
    assert '-n' in cmd
    assert '-i' in cmd
    assert 'gopro.mp4' in cmd
    assert 'hud.mp4' in cmd
    assert 'alpha.mp4' in cmd
    assert '-map' in cmd
    assert '[outv]' in cmd
    assert '[outa]' in cmd
    assert '-crf' in cmd
    assert '20' in cmd
    assert '-preset' in cmd
    assert 'fast' in cmd
    assert 'out.mp4' in cmd


def test_merge_success():
    merger = HudMerger()
    options = HudMergeOptions(
        gopro_path=Path('gopro.mp4'),
        hud_path=Path('hud.mp4'),
        hud_alpha_path=Path('alpha.mp4'),
        output_path=Path('merged.mp4'),
    )
    dummy_meta = VideoMetadata(
        width=1920,
        height=1080,
        duration_ms=30000,
        has_audio=False,
    )

    with (
        patch.object(merger, 'probe_video', return_value=dummy_meta),
        patch.object(merger, 'get_best_h264_encoder', return_value='libx264'),
        patch('pathlib.Path.mkdir'),
        patch('subprocess.run') as mock_run,
    ):
        merger.merge(options=options)
        mock_run.assert_called_once()


def test_merge_failure():
    merger = HudMerger()
    options = HudMergeOptions(
        gopro_path=Path('gopro.mp4'),
        hud_path=Path('hud.mp4'),
        hud_alpha_path=Path('alpha.mp4'),
        output_path=Path('merged.mp4'),
    )
    dummy_meta = VideoMetadata(
        width=1920,
        height=1080,
        duration_ms=30000,
        has_audio=False,
    )

    with (
        patch.object(merger, 'probe_video', return_value=dummy_meta),
        patch('pathlib.Path.mkdir'),
        patch(
            'subprocess.run',
            side_effect=subprocess.CalledProcessError(1, 'ffmpeg'),
        ),
    ):
        with pytest.raises(RuntimeError, match='FFmpeg merge failed'):
            merger.merge(options=options)


def test_build_filter_complex_with_lut():
    merger = HudMerger()
    gopro = VideoMetadata(
        width=1920,
        height=1080,
        duration_ms=50000,
        has_audio=False,
    )
    hud = VideoMetadata(
        width=1920,
        height=1080,
        duration_ms=50000,
        has_audio=False,
    )

    filter_str = merger.build_filter_complex(
        gopro_meta=gopro,
        hud_meta=hud,
        final_duration_ms=50000,
        fade_duration_ms=5000,
        fade_start_ms=45000,
        lut_path=Path('luts/grade.cube'),
    )

    assert (
        "[0:v]trim=duration=50.000,lut3d=file='luts/grade.cube',"
        'fade=t=out:st=45.000:d=5.000[gopro_v]' in filter_str
    )
    assert '[1:v][2:v]alphamerge[ovr]' in filter_str


def test_build_ffmpeg_command_with_lut():
    merger = HudMerger()
    options = HudMergeOptions(
        gopro_path=Path('gopro.mp4'),
        hud_path=Path('hud.mp4'),
        hud_alpha_path=Path('alpha.mp4'),
        output_path=Path('out.mp4'),
        lut_path=Path('grade.cube'),
    )
    gopro = VideoMetadata(
        width=1920,
        height=1080,
        duration_ms=40000,
        has_audio=False,
    )
    hud = VideoMetadata(
        width=1920,
        height=1080,
        duration_ms=40000,
        has_audio=False,
    )

    cmd = merger.build_ffmpeg_command(
        options=options,
        gopro_meta=gopro,
        hud_meta=hud,
    )
    filter_complex_arg = cmd[cmd.index('-filter_complex') + 1]
    assert "lut3d=file='grade.cube'" in filter_complex_arg


def test_merge_lut_file_not_found():
    merger = HudMerger()
    options = HudMergeOptions(
        gopro_path=Path('gopro.mp4'),
        hud_path=Path('hud.mp4'),
        hud_alpha_path=Path('alpha.mp4'),
        output_path=Path('merged.mp4'),
        lut_path=Path('non_existent.cube'),
    )
    with pytest.raises(FileNotFoundError, match='LUT file not found'):
        merger.merge(options=options)


def test_merge_lut_path_is_directory(tmp_path: Path):
    merger = HudMerger()
    options = HudMergeOptions(
        gopro_path=Path('gopro.mp4'),
        hud_path=Path('hud.mp4'),
        hud_alpha_path=Path('alpha.mp4'),
        output_path=Path('merged.mp4'),
        lut_path=tmp_path,
    )
    with pytest.raises(FileNotFoundError, match='LUT file not found'):
        merger.merge(options=options)


def test_merge_lut_file_unparseable_fails():
    merger = HudMerger()
    options = HudMergeOptions(
        gopro_path=Path('gopro.mp4'),
        hud_path=Path('hud.mp4'),
        hud_alpha_path=Path('alpha.mp4'),
        output_path=Path('merged.mp4'),
        lut_path=Path('corrupt.cube'),
    )
    dummy_meta = VideoMetadata(
        width=1920,
        height=1080,
        duration_ms=30000,
        has_audio=False,
    )

    with (
        patch('pathlib.Path.is_file', return_value=True),
        patch.object(merger, 'probe_video', return_value=dummy_meta),
        patch('pathlib.Path.mkdir'),
        patch(
            'subprocess.run',
            side_effect=subprocess.CalledProcessError(1, ['ffmpeg']),
        ),
    ):
        with pytest.raises(
            RuntimeError, match='FFmpeg merge failed with code 1'
        ):
            merger.merge(options=options)


def test_merge_with_lut_success():
    merger = HudMerger()
    options = HudMergeOptions(
        gopro_path=Path('gopro.mp4'),
        hud_path=Path('hud.mp4'),
        hud_alpha_path=Path('alpha.mp4'),
        output_path=Path('merged.mp4'),
        lut_path=Path('grade.cube'),
    )
    dummy_meta = VideoMetadata(
        width=1920,
        height=1080,
        duration_ms=30000,
        has_audio=False,
    )

    with (
        patch('pathlib.Path.is_file', return_value=True),
        patch.object(merger, 'probe_video', return_value=dummy_meta),
        patch.object(merger, 'get_best_h264_encoder', return_value='libx264'),
        patch('pathlib.Path.mkdir'),
        patch('subprocess.run') as mock_run,
    ):
        merger.merge(options=options)
        mock_run.assert_called_once()


def test_hud_merge_options_custom_start_ms():
    options = HudMergeOptions(
        gopro_path=Path('gopro.mp4'),
        hud_path=Path('hud.mp4'),
        hud_alpha_path=Path('alpha.mp4'),
        output_path=Path('out.mp4'),
        start_ms=13000,
    )
    assert options.start_ms == 13000


def test_calculate_sync_parameters_with_start_ms():
    merger = HudMerger()
    # GoPro total duration 60000ms, start_ms 13000ms ->
    # effective duration 47000ms.
    # HUD duration 50000ms. GoPro active = 47000ms.
    final_dur, fade_dur, fade_st = merger.calculate_sync_parameters(
        gopro_duration_ms=60000,
        hud_duration_ms=50000,
        requested_fade_duration_ms=5000,
        start_ms=13000,
    )
    assert final_dur == 50000
    assert fade_dur == 5000
    assert fade_st == 42000


def test_build_filter_complex_with_start_ms():
    merger = HudMerger()
    gopro = VideoMetadata(
        width=1920,
        height=1080,
        duration_ms=60000,
        has_audio=True,
    )
    hud = VideoMetadata(
        width=1920,
        height=1080,
        duration_ms=50000,
        has_audio=True,
    )

    filter_str = merger.build_filter_complex(
        gopro_meta=gopro,
        hud_meta=hud,
        final_duration_ms=50000,
        fade_duration_ms=5000,
        fade_start_ms=42000,
        start_ms=13000,
    )

    assert 'trim=start=13.000:duration=47.000,setpts=PTS-STARTPTS' in filter_str
    assert 'fade=t=out:st=42.000:d=5.000' in filter_str
    assert 'tpad=stop_mode=add:color=black:stop_duration=3.000' in filter_str
    assert (
        'atrim=start=13.000:duration=47.000,asetpts=PTS-STARTPTS,'
        'afade=t=out:st=42.000:d=5.000[outa]' in filter_str
    )


def test_build_ffmpeg_command_with_ffmpeg_parameters_str():
    merger = HudMerger()
    options = HudMergeOptions(
        gopro_path=Path('gopro.mp4'),
        hud_path=Path('hud.mp4'),
        hud_alpha_path=Path('alpha.mp4'),
        output_path=Path('out.mp4'),
        ffmpeg_parameters='-c:v libx265 -crf 20',
    )
    gopro = VideoMetadata(
        width=1920,
        height=1080,
        duration_ms=40000,
        has_audio=False,
    )
    hud = VideoMetadata(
        width=1920,
        height=1080,
        duration_ms=50000,
        has_audio=False,
    )

    cmd = merger.build_ffmpeg_command(
        options=options,
        gopro_meta=gopro,
        hud_meta=hud,
    )

    assert '-c:v' in cmd
    assert 'libx265' in cmd
    assert '-crf' in cmd
    assert '20' in cmd
    assert cmd[-5:] == ['-c:v', 'libx265', '-crf', '20', 'out.mp4']


def test_build_ffmpeg_command_with_ffmpeg_parameters_list():
    merger = HudMerger()
    options = HudMergeOptions(
        gopro_path=Path('gopro.mp4'),
        hud_path=Path('hud.mp4'),
        hud_alpha_path=Path('alpha.mp4'),
        output_path=Path('out.mp4'),
        ffmpeg_parameters=['-threads', '4', '-b:v', '5M'],
    )
    gopro = VideoMetadata(
        width=1920,
        height=1080,
        duration_ms=40000,
        has_audio=False,
    )
    hud = VideoMetadata(
        width=1920,
        height=1080,
        duration_ms=50000,
        has_audio=False,
    )

    cmd = merger.build_ffmpeg_command(
        options=options,
        gopro_meta=gopro,
        hud_meta=hud,
    )

    assert cmd[-5:] == ['-threads', '4', '-b:v', '5M', 'out.mp4']


def test_build_ffmpeg_command_with_empty_ffmpeg_parameters():
    merger = HudMerger()
    options = HudMergeOptions(
        gopro_path=Path('gopro.mp4'),
        hud_path=Path('hud.mp4'),
        hud_alpha_path=Path('alpha.mp4'),
        output_path=Path('out.mp4'),
        ffmpeg_parameters='   ',
    )
    gopro = VideoMetadata(
        width=1920,
        height=1080,
        duration_ms=40000,
        has_audio=False,
    )
    hud = VideoMetadata(
        width=1920,
        height=1080,
        duration_ms=50000,
        has_audio=False,
    )

    cmd = merger.build_ffmpeg_command(
        options=options,
        gopro_meta=gopro,
        hud_meta=hud,
    )

    assert cmd[-4:] == ['yuv420p', '-movflags', '+faststart', 'out.mp4']


def test_merge_with_ffmpeg_parameters():
    merger = HudMerger()
    options = HudMergeOptions(
        gopro_path=Path('gopro.mp4'),
        hud_path=Path('hud.mp4'),
        hud_alpha_path=Path('alpha.mp4'),
        output_path=Path('merged.mp4'),
        ffmpeg_parameters='-preset fast',
    )
    dummy_meta = VideoMetadata(
        width=1920,
        height=1080,
        duration_ms=30000,
        has_audio=False,
    )

    with (
        patch.object(merger, 'probe_video', return_value=dummy_meta),
        patch.object(merger, 'get_best_h264_encoder', return_value='libx264'),
        patch('pathlib.Path.mkdir'),
        patch('subprocess.run') as mock_run,
    ):
        merger.merge(options=options)
        mock_run.assert_called_once()
        called_cmd = mock_run.call_args[0][0]
        assert '-preset' in called_cmd
        assert 'fast' in called_cmd
        assert called_cmd[-1] == 'merged.mp4'


def test_hud_merge_options_gopro_paths_property():
    single = HudMergeOptions(
        gopro_path=Path('single.mp4'),
        hud_path=Path('hud.mp4'),
        hud_alpha_path=Path('alpha.mp4'),
        output_path=Path('merged.mp4'),
    )
    assert single.gopro_paths == [Path('single.mp4')]

    dual = HudMergeOptions(
        gopro_path=Path('part1.mp4'),
        hud_path=Path('hud.mp4'),
        hud_alpha_path=Path('alpha.mp4'),
        output_path=Path('merged.mp4'),
        gopro_2_path=Path('part2.mp4'),
    )
    assert dual.gopro_paths == [Path('part1.mp4'), Path('part2.mp4')]

    multi_list = HudMergeOptions(
        gopro_path=[Path('a.mp4'), Path('b.mp4')],
        hud_path=Path('hud.mp4'),
        hud_alpha_path=Path('alpha.mp4'),
        output_path=Path('merged.mp4'),
    )
    assert multi_list.gopro_paths == [Path('a.mp4'), Path('b.mp4')]


def test_build_concat_filter_single_and_multi():
    merger = HudMerger()
    meta1 = VideoMetadata(
        width=1920, height=1080, duration_ms=10000, has_audio=True
    )
    meta2 = VideoMetadata(
        width=1920, height=1080, duration_ms=12000, has_audio=True
    )
    meta_no_audio = VideoMetadata(
        width=1920, height=1080, duration_ms=8000, has_audio=False
    )

    lines_single, v_single, a_single, has_a = merger._build_concat_filter(
        metas=[meta1]
    )
    assert lines_single == []
    assert v_single == '[0:v]'
    assert a_single == '[0:a]'
    assert has_a is True

    lines_dual, v_dual, a_dual, has_a2 = merger._build_concat_filter(
        metas=[meta1, meta2]
    )
    assert len(lines_dual) == 1
    assert 'concat=n=2:v=1:a=1' in lines_dual[0]
    assert v_dual == '[gopro_raw_v]'
    assert a_dual == '[gopro_raw_a]'
    assert has_a2 is True

    lines_na, v_na, a_na, has_na = merger._build_concat_filter(
        metas=[meta1, meta_no_audio]
    )
    assert len(lines_na) == 1
    assert 'concat=n=2:v=1:a=0' in lines_na[0]
    assert v_na == '[gopro_raw_v]'


def test_build_filter_complex_multi_gopro_with_start_ms():
    merger = HudMerger()
    meta1 = VideoMetadata(
        width=1920, height=1080, duration_ms=20000, has_audio=True
    )
    meta2 = VideoMetadata(
        width=1920, height=1080, duration_ms=25000, has_audio=True
    )
    hud_meta = VideoMetadata(
        width=1920, height=1080, duration_ms=40000, has_audio=False
    )

    filter_str = merger.build_filter_complex(
        gopro_meta=[meta1, meta2],
        hud_meta=hud_meta,
        final_duration_ms=40000,
        fade_duration_ms=5000,
        fade_start_ms=35000,
        start_ms=3000,
    )

    assert '[0:v][0:a][1:v][1:a]concat=n=2:v=1:a=1' in filter_str
    assert '[gopro_raw_v]trim=start=3.000:duration=40.000' in filter_str
    assert '[2:v][3:v]alphamerge[ovr]' in filter_str
    assert '[gopro_v][ovr]overlay=shortest=0[merged_v]' in filter_str
    assert '[merged_v]trim=duration=40.000[outv]' in filter_str
    assert '[gopro_raw_a]atrim=start=3.000:duration=40.000' in filter_str


def test_build_ffmpeg_command_multiple_gopros():
    merger = HudMerger()
    options = HudMergeOptions(
        gopro_path=Path('part1.mp4'),
        hud_path=Path('hud.mp4'),
        hud_alpha_path=Path('alpha.mp4'),
        output_path=Path('out.mp4'),
        gopro_2_path=Path('part2.mp4'),
    )
    meta1 = VideoMetadata(
        width=1920, height=1080, duration_ms=30000, has_audio=True
    )
    meta2 = VideoMetadata(
        width=1920, height=1080, duration_ms=30000, has_audio=True
    )
    hud_meta = VideoMetadata(
        width=1920, height=1080, duration_ms=55000, has_audio=False
    )

    cmd = merger.build_ffmpeg_command(
        options=options,
        gopro_meta=[meta1, meta2],
        hud_meta=hud_meta,
    )

    input_indices = [idx for idx, arg in enumerate(cmd) if arg == '-i']
    inputs = [cmd[idx + 1] for idx in input_indices]
    assert inputs == ['part1.mp4', 'part2.mp4', 'hud.mp4', 'alpha.mp4']
    assert '-map' in cmd
    assert '[outv]' in cmd
    assert '[outa]' in cmd


def test_merge_multiple_gopros_executes():
    merger = HudMerger()
    options = HudMergeOptions(
        gopro_path=Path('first.mp4'),
        hud_path=Path('hud.mp4'),
        hud_alpha_path=Path('alpha.mp4'),
        output_path=Path('final_out.mp4'),
        gopro_2_path=Path('second.mp4'),
    )
    dummy_meta = VideoMetadata(
        width=1920, height=1080, duration_ms=25000, has_audio=True
    )

    with (
        patch.object(merger, 'probe_video', return_value=dummy_meta) as mock_p,
        patch.object(merger, 'get_best_h264_encoder', return_value='libx264'),
        patch('pathlib.Path.mkdir'),
        patch('subprocess.run') as mock_run,
    ):
        merger.merge(options=options)
        assert mock_p.call_count == 3  # first, second, hud
        mock_run.assert_called_once()
        cmd = mock_run.call_args[0][0]
        assert 'first.mp4' in cmd
        assert 'second.mp4' in cmd


def test_build_ffmpeg_command_with_custom_codec_nvenc():
    merger = HudMerger()
    options = HudMergeOptions(
        gopro_path=Path('gopro.mp4'),
        hud_path=Path('hud.mp4'),
        hud_alpha_path=Path('alpha.mp4'),
        output_path=Path('out.mp4'),
        codec='h264_nvenc',
        crf=22,
    )
    gopro = VideoMetadata(
        width=1920,
        height=1080,
        duration_ms=40000,
        has_audio=False,
    )
    hud = VideoMetadata(
        width=1920,
        height=1080,
        duration_ms=50000,
        has_audio=False,
    )

    cmd = merger.build_ffmpeg_command(
        options=options,
        gopro_meta=gopro,
        hud_meta=hud,
    )

    assert '-c:v' in cmd
    idx = cmd.index('-c:v')
    assert cmd[idx + 1] == 'h264_nvenc'
    assert '-cq' in cmd
    idx_cq = cmd.index('-cq')
    assert cmd[idx_cq + 1] == '22'
    assert '-crf' not in cmd


def test_merger_get_best_h264_encoder_cached():
    merger = HudMerger()
    with patch(
        'lfdata.video.hud_merger.get_best_h264_encoder',
        return_value='h264_nvenc',
    ) as mock_detect:
        enc1 = merger.get_best_h264_encoder()
        enc2 = merger.get_best_h264_encoder()
        assert enc1 == 'h264_nvenc'
        assert enc2 == 'h264_nvenc'
        mock_detect.assert_called_once()


def test_build_ffmpeg_command_folds_vf_into_filter_complex():
    merger = HudMerger()
    options = HudMergeOptions(
        gopro_path=Path('gopro.mp4'),
        hud_path=Path('hud.mp4'),
        hud_alpha_path=Path('alpha.mp4'),
        output_path=Path('out.mp4'),
        ffmpeg_parameters='-vf "hqdn3d=4.0:3.0:6.0:4.5" -b:v 15M',
    )
    gopro = VideoMetadata(
        width=1920,
        height=1080,
        duration_ms=40000,
        has_audio=True,
    )
    hud = VideoMetadata(
        width=1920,
        height=1080,
        duration_ms=50000,
        has_audio=False,
    )

    cmd = merger.build_ffmpeg_command(
        options=options,
        gopro_meta=gopro,
        hud_meta=hud,
    )

    assert '-vf' not in cmd
    assert '-b:v' in cmd
    assert '15M' in cmd
    fc_idx = cmd.index('-filter_complex')
    fc = cmd[fc_idx + 1]
    assert 'hqdn3d=4.0:3.0:6.0:4.5' in fc
    assert fc.index('hqdn3d=4.0:3.0:6.0:4.5') < fc.index('[gopro_v]')
    assert fc.index('[gopro_v]') < fc.index('overlay=')


def test_build_ffmpeg_command_folds_af_and_filter_v_into_filter_complex():
    merger = HudMerger()
    options = HudMergeOptions(
        gopro_path=Path('gopro.mp4'),
        hud_path=Path('hud.mp4'),
        hud_alpha_path=Path('alpha.mp4'),
        output_path=Path('out.mp4'),
        ffmpeg_parameters=[
            '-filter:v',
            'eq=brightness=0.05',
            '-af',
            'volume=0.8',
        ],
    )
    gopro = VideoMetadata(
        width=1920,
        height=1080,
        duration_ms=40000,
        has_audio=True,
    )
    hud = VideoMetadata(
        width=1920,
        height=1080,
        duration_ms=50000,
        has_audio=False,
    )

    cmd = merger.build_ffmpeg_command(
        options=options,
        gopro_meta=gopro,
        hud_meta=hud,
    )

    assert '-filter:v' not in cmd
    assert '-af' not in cmd
    fc = cmd[cmd.index('-filter_complex') + 1]
    assert 'eq=brightness=0.05' in fc
    assert fc.index('eq=brightness=0.05') < fc.index('[gopro_v]')
    assert '[pre_outa]volume=0.8[outa]' in fc


def test_build_ffmpeg_command_ignores_af_when_no_audio_stream():
    merger = HudMerger()
    options = HudMergeOptions(
        gopro_path=Path('gopro.mp4'),
        hud_path=Path('hud.mp4'),
        hud_alpha_path=Path('alpha.mp4'),
        output_path=Path('out.mp4'),
        ffmpeg_parameters='-af volume=0.8 -filter hqdn3d=4.0:3.0:6.0:4.5',
    )
    gopro = VideoMetadata(
        width=1920,
        height=1080,
        duration_ms=40000,
        has_audio=False,
    )
    hud = VideoMetadata(
        width=1920,
        height=1080,
        duration_ms=50000,
        has_audio=False,
    )

    cmd = merger.build_ffmpeg_command(
        options=options,
        gopro_meta=gopro,
        hud_meta=hud,
    )

    assert '-af' not in cmd
    assert '-filter' not in cmd
    fc = cmd[cmd.index('-filter_complex') + 1]
    assert 'hqdn3d=4.0:3.0:6.0:4.5' in fc
    assert fc.index('hqdn3d=4.0:3.0:6.0:4.5') < fc.index('[gopro_v]')
    assert '[outa]' not in fc


def test_video_metadata_10bit_detection_and_probe():
    assert VideoMetadata(1920, 1080, 1000, True, 'yuv420p').is_10bit is False
    assert VideoMetadata(1920, 1080, 1000, True, 'yuv420p10le').is_10bit is True
    assert VideoMetadata(1920, 1080, 1000, True, 'p010le').is_10bit is True

    raw_json = """
    {
        "streams": [
            {
                "codec_type": "video",
                "width": 3840,
                "height": 2160,
                "duration": "60.000",
                "pix_fmt": "yuv420p10le"
            }
        ],
        "format": {"duration": "60.000"}
    }
    """
    merger = HudMerger()
    meta = merger._parse_probe_json(raw_json=raw_json)
    assert meta.pix_fmt == 'yuv420p10le'
    assert meta.is_10bit is True


def test_build_ffmpeg_command_10bit_gopro_preserves_10bit_and_audio_bitrate():
    merger = HudMerger()
    options = HudMergeOptions(
        gopro_path=Path('gopro.mp4'),
        hud_path=Path('hud.mp4'),
        hud_alpha_path=Path('alpha.mp4'),
        output_path=Path('out.mp4'),
        lut_path=Path('grade.cube'),
        ffmpeg_parameters='-vf "hqdn3d=4.0:3.0:6.0:4.5"',
    )
    gopro = VideoMetadata(
        width=3840,
        height=2160,
        duration_ms=40000,
        has_audio=True,
        pix_fmt='yuv420p10le',
    )
    hud = VideoMetadata(
        width=1920,
        height=1080,
        duration_ms=50000,
        has_audio=False,
    )

    with patch.object(
        merger, 'get_best_10bit_encoder', return_value='hevc_nvenc'
    ):
        cmd = merger.build_ffmpeg_command(
            options=options,
            gopro_meta=gopro,
            hud_meta=hud,
        )

    assert cmd[cmd.index('-c:v') + 1] == 'hevc_nvenc'
    assert cmd[cmd.index('-pix_fmt') + 1] == 'p010le'
    assert cmd[cmd.index('-b:a') + 1] == '320k'
    fc = cmd[cmd.index('-filter_complex') + 1]
    assert 'overlay=shortest=0:format=yuv420p10' in fc
    assert fc.index('hqdn3d=4.0:3.0:6.0:4.5') < fc.index('lut3d=')
    assert fc.index('lut3d=') < fc.index('[gopro_v]')


def test_build_ffmpeg_command_respects_codec_override_in_ffmpeg_parameters():
    merger = HudMerger()
    options = HudMergeOptions(
        gopro_path=Path('gopro.mp4'),
        hud_path=Path('hud.mp4'),
        hud_alpha_path=Path('alpha.mp4'),
        output_path=Path('out.mp4'),
        ffmpeg_parameters='-c:v libx265 -crf 16 -pix_fmt yuv420p10le',
    )
    gopro = VideoMetadata(
        width=1920,
        height=1080,
        duration_ms=40000,
        has_audio=False,
        pix_fmt='yuv420p10le',
    )
    hud = VideoMetadata(
        width=1920,
        height=1080,
        duration_ms=50000,
        has_audio=False,
    )

    cmd = merger.build_ffmpeg_command(
        options=options,
        gopro_meta=gopro,
        hud_meta=hud,
    )

    assert cmd.count('-c:v') == 1
    assert cmd[cmd.index('-c:v') + 1] == 'libx265'
    assert cmd.count('-pix_fmt') == 1
    assert cmd[cmd.index('-pix_fmt') + 1] == 'yuv420p10le'
    assert '-multipass' not in cmd


def test_calculate_sync_parameters_with_hud_start_and_duration():
    merger = HudMerger()
    final_ms, fade_dur_ms, fade_st_ms = merger.calculate_sync_parameters(
        gopro_duration_ms=100000,
        hud_duration_ms=80000,
        requested_fade_duration_ms=5000,
        start_ms=18000,
        hud_start_ms=3000,
        duration_ms=5000,
    )
    assert final_ms == 5000
    assert fade_dur_ms == 5000
    assert fade_st_ms == 0

    final_ms2, fade_dur_ms2, fade_st_ms2 = merger.calculate_sync_parameters(
        gopro_duration_ms=100000,
        hud_duration_ms=80000,
        requested_fade_duration_ms=5000,
        start_ms=18000,
        hud_start_ms=3000,
        duration_ms=None,
    )
    assert final_ms2 == 77000
    assert fade_dur_ms2 == 5000
    assert fade_st_ms2 == 72000


def test_build_filter_complex_with_hud_start_and_duration():
    merger = HudMerger()
    gopro = VideoMetadata(
        width=1920,
        height=1080,
        duration_ms=100000,
        has_audio=True,
    )
    hud = VideoMetadata(
        width=1920,
        height=1080,
        duration_ms=80000,
        has_audio=False,
    )
    options = HudMergeOptions(
        gopro_path=Path('gopro.mp4'),
        hud_path=Path('hud.mp4'),
        hud_alpha_path=Path('alpha.mp4'),
        output_path=Path('out.mp4'),
        start_ms=18000,
        hud_start_ms=3000,
        duration_ms=5000,
    )
    cmd = merger.build_ffmpeg_command(
        options=options,
        gopro_meta=gopro,
        hud_meta=hud,
    )
    fc = cmd[cmd.index('-filter_complex') + 1]
    assert '[0:v]trim=start=18.000:duration=5.000,setpts=PTS-STARTPTS' in fc
    assert '[1:v]trim=start=3.000,setpts=PTS-STARTPTS[hud_tr]' in fc
    assert '[2:v]trim=start=3.000,setpts=PTS-STARTPTS[alpha_tr]' in fc
    assert '[hud_tr][alpha_tr]alphamerge[ovr]' in fc
    assert '[merged_v]trim=duration=5.000[outv]' in fc

    # Also test diff_res with hud_start_ms
    hud_scaled = VideoMetadata(
        width=1280,
        height=720,
        duration_ms=80000,
        has_audio=False,
    )
    fc_scaled = merger.build_filter_complex(
        gopro_meta=gopro,
        hud_meta=hud_scaled,
        final_duration_ms=5000,
        fade_duration_ms=5000,
        fade_start_ms=0,
        start_ms=18000,
        hud_start_ms=3000,
    )
    assert (
        '[1:v]trim=start=3.000,setpts=PTS-STARTPTS,'
        'scale=1920:1080:flags=lanczos[hud_sc]' in fc_scaled
    )
    assert (
        '[2:v]trim=start=3.000,setpts=PTS-STARTPTS,'
        'scale=1920:1080:flags=lanczos[alpha_sc]' in fc_scaled
    )


def test_has_same_aspect_ratio():
    merger = HudMerger()
    assert merger._has_same_aspect_ratio(
        first=(1920, 1080), second=(3840, 2160)
    )
    assert not merger._has_same_aspect_ratio(
        first=(1920, 1080), second=(1080, 1920)
    )
    assert merger._has_same_aspect_ratio(first=(0, 1080), second=(1080, 1920))


def test_resolve_output_resolution_invalid_raises():
    merger = HudMerger()
    gopro = VideoMetadata(
        width=1920, height=1080, duration_ms=10000, has_audio=False
    )
    hud = VideoMetadata(
        width=1080, height=1920, duration_ms=10000, has_audio=False
    )
    with pytest.raises(ValueError, match='positive'):
        merger._resolve_output_resolution(
            primary_meta=gopro,
            hud_meta=hud,
            output_resolution=(0, 1920),
        )


def test_build_filter_complex_portrait_hud_crops_landscape_gopro():
    merger = HudMerger()
    gopro = VideoMetadata(
        width=1920,
        height=1080,
        duration_ms=60000,
        has_audio=True,
    )
    hud = VideoMetadata(
        width=1080,
        height=1920,
        duration_ms=60000,
        has_audio=False,
    )

    filter_str = merger.build_filter_complex(
        gopro_meta=gopro,
        hud_meta=hud,
        final_duration_ms=60000,
        fade_duration_ms=5000,
        fade_start_ms=55000,
    )

    expected_scale = (
        'scale=1080:1920:force_original_aspect_ratio=increase:'
        'force_divisible_by=2:flags=lanczos'
    )
    expected_crop = 'crop=1080:1920:(iw-1080)/2:(ih-1920)/2,setsar=1'
    assert expected_scale in filter_str
    assert expected_crop in filter_str
    assert '[1:v][2:v]alphamerge[ovr]' in filter_str
    assert '[hud_sc]' not in filter_str


def test_build_filter_complex_portrait_crop_order_with_lut_and_tpad():
    merger = HudMerger()
    gopro = VideoMetadata(
        width=3840,
        height=2160,
        duration_ms=40000,
        has_audio=True,
    )
    hud = VideoMetadata(
        width=1080,
        height=1920,
        duration_ms=60000,
        has_audio=False,
    )

    filter_str = merger.build_filter_complex(
        gopro_meta=gopro,
        hud_meta=hud,
        final_duration_ms=60000,
        fade_duration_ms=5000,
        fade_start_ms=35000,
        lut_path=Path('grade.cube'),
    )

    assert filter_str.index('lut3d=') < filter_str.index('scale=1080:1920:')
    assert filter_str.index('setsar=1') < filter_str.index('fade=t=out:')
    assert filter_str.index('fade=t=out:') < filter_str.index('tpad=')


def test_build_ffmpeg_command_with_explicit_output_resolution():
    merger = HudMerger()
    gopro = VideoMetadata(
        width=1920,
        height=1080,
        duration_ms=40000,
        has_audio=False,
    )
    hud_same_ar = VideoMetadata(
        width=720,
        height=1280,
        duration_ms=40000,
        has_audio=False,
    )
    options = HudMergeOptions(
        gopro_path=Path('gopro.mp4'),
        hud_path=Path('hud.mp4'),
        hud_alpha_path=Path('alpha.mp4'),
        output_path=Path('out.mp4'),
        output_resolution=(1080, 1920),
    )

    cmd = merger.build_ffmpeg_command(
        options=options,
        gopro_meta=gopro,
        hud_meta=hud_same_ar,
    )
    fc = cmd[cmd.index('-filter_complex') + 1]
    assert 'crop=1080:1920:(iw-1080)/2:(ih-1920)/2,setsar=1' in fc
    assert '[1:v]scale=1080:1920:flags=lanczos[hud_sc]' in fc
    assert '[2:v]scale=1080:1920:flags=lanczos[alpha_sc]' in fc

    hud_diff_ar = VideoMetadata(
        width=1920,
        height=1080,
        duration_ms=40000,
        has_audio=False,
    )
    fc_diff = merger.build_filter_complex(
        gopro_meta=gopro,
        hud_meta=hud_diff_ar,
        final_duration_ms=40000,
        fade_duration_ms=5000,
        fade_start_ms=35000,
        output_resolution=(1080, 1920),
    )
    assert 'force_original_aspect_ratio=decrease' in fc_diff
    assert 'pad=1080:1920:(ow-iw)/2:(oh-ih)/2:black' in fc_diff
