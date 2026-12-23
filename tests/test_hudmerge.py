from pathlib import Path
from unittest.mock import patch

import pytest

from lfdata.video.hud_merger import HudMergeOptions, VideoMetadata
from lfdata.video.hudmerge import (
    build_argument_parser,
    main,
    parse_options,
    parse_resolution,
    run_merge,
)


def test_build_argument_parser_required_arguments():
    parser = build_argument_parser()
    args = parser.parse_args(['gopro.mp4', 'hud.mp4', 'alpha.mp4'])
    assert args.gopro == 'gopro.mp4'
    assert args.hud == 'hud.mp4'
    assert args.hud_alpha == 'alpha.mp4'
    assert args.output is None
    assert args.fade_duration_ms == 5000
    assert args.crf == 18
    assert args.preset == 'medium'
    assert args.lut is None
    assert args.dry_run is False


def test_build_argument_parser_custom_options():
    parser = build_argument_parser()
    args = parser.parse_args(
        [
            'gopro.mp4',
            'hud.mp4',
            'alpha.mp4',
            '-o',
            'custom_out.mp4',
            '--fade_duration_ms',
            '3000',
            '--crf',
            '22',
            '--preset',
            'veryslow',
            '--lut',
            'color/grade.cube',
            '--dry-run',
        ]
    )
    assert args.output == 'custom_out.mp4'
    assert args.fade_duration_ms == 3000
    assert args.crf == 22
    assert args.preset == 'veryslow'
    assert args.lut == 'color/grade.cube'
    assert args.dry_run is True


def test_build_argument_parser_cube_alias():
    parser = build_argument_parser()
    args = parser.parse_args(
        ['gopro.mp4', 'hud.mp4', 'alpha.mp4', '--cube', 'my_grade.cube']
    )
    assert args.lut == 'my_grade.cube'


def test_parse_options_default_output():
    parser = build_argument_parser()
    args = parser.parse_args(['videos/gopro.mp4', 'hud.mp4', 'alpha.mp4'])
    options = parse_options(args=args)

    assert options.gopro_path == Path('videos/gopro.mp4')
    assert options.hud_path == Path('hud.mp4')
    assert options.hud_alpha_path == Path('alpha.mp4')
    assert options.output_path == Path('videos/gopro-merged.mp4')
    assert options.lut_path is None


def test_parse_options_with_lut():
    parser = build_argument_parser()
    args = parser.parse_args(
        ['gopro.mp4', 'hud.mp4', 'alpha.mp4', '--lut', 'grades/lut.cube']
    )
    options = parse_options(args=args)

    assert options.lut_path == Path('grades/lut.cube')


def test_parse_options_custom_output():
    parser = build_argument_parser()
    args = parser.parse_args(
        ['gopro.mp4', 'hud.mp4', 'alpha.mp4', '-o', 'final.mp4']
    )
    options = parse_options(args=args)

    assert options.output_path == Path('final.mp4')


def test_run_merge_dry_run(capsys):
    options = HudMergeOptions(
        gopro_path=Path('gopro.mp4'),
        hud_path=Path('hud.mp4'),
        hud_alpha_path=Path('alpha.mp4'),
        output_path=Path('merged.mp4'),
    )
    dummy_meta = VideoMetadata(
        width=1920,
        height=1080,
        duration_ms=60000,
        has_audio=False,
    )

    with patch(
        'lfdata.video.hud_merger.HudMerger.probe_video',
        return_value=dummy_meta,
    ):
        code = run_merge(options=options, dry_run=True)
        assert code == 0
        captured = capsys.readouterr()
        assert 'Dry run FFmpeg command:' in captured.out
        assert 'ffmpeg' in captured.out


def test_run_merge_live():
    options = HudMergeOptions(
        gopro_path=Path('gopro.mp4'),
        hud_path=Path('hud.mp4'),
        hud_alpha_path=Path('alpha.mp4'),
        output_path=Path('merged.mp4'),
    )

    with patch('lfdata.video.hud_merger.HudMerger.merge') as mock_merge:
        code = run_merge(options=options, dry_run=False)
        assert code == 0
        mock_merge.assert_called_once_with(options=options)


def test_main_success():
    with patch(
        'lfdata.video.hudmerge.run_merge', return_value=0
    ) as mock_run_merge:
        exit_code = main(['gopro.mp4', 'hud.mp4', 'alpha.mp4'])
        assert exit_code == 0
        mock_run_merge.assert_called_once()


def test_main_error_handling(capsys):
    with patch(
        'lfdata.video.hudmerge.run_merge',
        side_effect=RuntimeError('Probing failed'),
    ):
        exit_code = main(['gopro.mp4', 'hud.mp4', 'alpha.mp4'])
        assert exit_code == 1
        captured = capsys.readouterr()
        assert 'Error: Probing failed' in captured.err


def test_build_argument_parser_start_ms():
    parser = build_argument_parser()
    args = parser.parse_args(
        ['gopro.mp4', 'hud.mp4', 'alpha.mp4', '--start_ms', '13000']
    )
    assert args.start_ms == 13000


def test_build_argument_parser_gopro_start_ms_alias():
    parser = build_argument_parser()
    args = parser.parse_args(
        ['gopro.mp4', 'hud.mp4', 'alpha.mp4', '--gopro_start_ms', '15000']
    )
    assert args.start_ms == 15000


def test_parse_options_with_start_ms():
    parser = build_argument_parser()
    args = parser.parse_args(
        ['gopro.mp4', 'hud.mp4', 'alpha.mp4', '--start_ms', '13000']
    )
    options = parse_options(args=args)
    assert options.start_ms == 13000


def test_build_argument_parser_ffmpeg_parameters():
    parser = build_argument_parser()
    args = parser.parse_args(
        [
            'gopro.mp4',
            'hud.mp4',
            'alpha.mp4',
            '--ffmpeg_parameters',
            '-c:v libx265 -crf 20',
        ]
    )
    assert args.ffmpeg_parameters == '-c:v libx265 -crf 20'


def test_build_argument_parser_ffmpeg_parameters_kebab_case():
    parser = build_argument_parser()
    args = parser.parse_args(
        [
            'gopro.mp4',
            'hud.mp4',
            'alpha.mp4',
            '--ffmpeg-parameters',
            '-threads 4',
        ]
    )
    assert args.ffmpeg_parameters == '-threads 4'


def test_parse_options_with_ffmpeg_parameters():
    parser = build_argument_parser()
    args = parser.parse_args(
        [
            'gopro.mp4',
            'hud.mp4',
            'alpha.mp4',
            '--ffmpeg_parameters',
            '-c:v libx265 -crf 20',
        ]
    )
    options = parse_options(args=args)
    assert options.ffmpeg_parameters == '-c:v libx265 -crf 20'


def test_parse_options_ffmpeg_parameters_default_none():
    parser = build_argument_parser()
    args = parser.parse_args(['gopro.mp4', 'hud.mp4', 'alpha.mp4'])
    options = parse_options(args=args)
    assert options.ffmpeg_parameters is None


def test_build_argument_parser_gopro_2():
    parser = build_argument_parser()
    args = parser.parse_args(
        ['gopro.mp4', 'hud.mp4', 'alpha.mp4', '--gopro_2', 'gopro2.mp4']
    )
    assert args.gopro_2 == 'gopro2.mp4'


def test_build_argument_parser_gopro_2_kebab_case():
    parser = build_argument_parser()
    args = parser.parse_args(
        ['gopro.mp4', 'hud.mp4', 'alpha.mp4', '--gopro-2', 'second.mp4']
    )
    assert args.gopro_2 == 'second.mp4'


def test_parse_options_with_gopro_2():
    parser = build_argument_parser()
    args = parser.parse_args(
        ['gopro.mp4', 'hud.mp4', 'alpha.mp4', '--gopro_2', 'gopro2.mp4']
    )
    options = parse_options(args=args)
    assert options.gopro_2_path == Path('gopro2.mp4')
    assert options.gopro_paths == [Path('gopro.mp4'), Path('gopro2.mp4')]


def test_run_merge_dry_run_multiple_gopros(capsys):
    options = HudMergeOptions(
        gopro_path=Path('gopro1.mp4'),
        hud_path=Path('hud.mp4'),
        hud_alpha_path=Path('alpha.mp4'),
        output_path=Path('merged.mp4'),
        gopro_2_path=Path('gopro2.mp4'),
    )
    dummy_meta = VideoMetadata(
        width=1920,
        height=1080,
        duration_ms=45000,
        has_audio=True,
    )

    with patch(
        'lfdata.video.hud_merger.HudMerger.probe_video',
        return_value=dummy_meta,
    ):
        code = run_merge(options=options, dry_run=True)
        assert code == 0
        captured = capsys.readouterr()
        assert 'Dry run FFmpeg command:' in captured.out
        assert 'concat=n=2:v=1:a=1' in captured.out
        assert '-i gopro1.mp4' in captured.out
        assert '-i gopro2.mp4' in captured.out


def test_main_with_gopro_2():
    with patch(
        'lfdata.video.hudmerge.run_merge', return_value=0
    ) as mock_run_merge:
        exit_code = main(
            [
                'gopro.mp4',
                'hud.mp4',
                'alpha.mp4',
                '--gopro_2',
                'gopro2.mp4',
            ]
        )
        assert exit_code == 0
        mock_run_merge.assert_called_once()
        opts = mock_run_merge.call_args[1]['options']
        assert opts.gopro_2_path == Path('gopro2.mp4')


def test_build_argument_parser_codec():
    parser = build_argument_parser()
    args = parser.parse_args(
        ['gopro.mp4', 'hud.mp4', 'alpha.mp4', '--codec', 'h264_nvenc']
    )
    assert args.codec == 'h264_nvenc'


def test_parse_options_with_codec():
    parser = build_argument_parser()
    args = parser.parse_args(
        ['gopro.mp4', 'hud.mp4', 'alpha.mp4', '--codec', 'h264_amf']
    )
    options = parse_options(args=args)
    assert options.codec == 'h264_amf'


def test_parse_options_with_hud_start_and_duration():
    parser = build_argument_parser()
    args = parser.parse_args(
        [
            'gopro.mp4',
            'hud.mp4',
            'alpha.mp4',
            '--hud_start_ms',
            '3000',
            '--duration_ms',
            '5000',
        ]
    )
    options = parse_options(args=args)
    assert options.hud_start_ms == 3000
    assert options.duration_ms == 5000
    assert options.output_resolution is None


def test_parse_resolution_valid():
    assert parse_resolution(raw_resolution='1080x1920') == (1080, 1920)
    assert parse_resolution(raw_resolution=' 1920X1080 ') == (1920, 1080)


def test_parse_resolution_invalid():
    for invalid in ('1080', '1080xabc', '0x1080', '-1080x1920', '1081x1920'):
        with pytest.raises(ValueError):
            parse_resolution(raw_resolution=invalid)


def test_parse_options_with_resolution():
    parser = build_argument_parser()
    args = parser.parse_args(
        [
            'gopro.mp4',
            'hud.mp4',
            'alpha.mp4',
            '--resolution',
            '1080x1920',
        ]
    )
    options = parse_options(args=args)
    assert options.output_resolution == (1080, 1920)
