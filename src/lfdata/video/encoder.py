"""Video encoder detection and hardware acceleration utilities.

This module provides detection of GPU hardware-accelerated H.264 and 10-bit
HEVC video encoders (NVENC, AMF, QSV, VideoToolbox) with automatic fallback to
CPU encoders (libx264, libx265), along with helper functions to construct
encoder-specific quality parameters and output pixel formats.

Usage example:
    from lfdata.video.encoder import (
        build_encoder_quality_args,
        get_best_10bit_encoder,
        get_best_h264_encoder,
        get_encoder_details,
        select_output_pix_fmt,
    )

    encoder = get_best_h264_encoder()
    print(f'Using {encoder}: {get_encoder_details(encoder)}')
    args = build_encoder_quality_args(
        codec=encoder, crf=18, preset='medium'
    )
"""

from __future__ import annotations

import subprocess

from lfdata.video.constants import (
    NVENC_LOOKAHEAD_FRAMES,
    PIX_FMT_8BIT,
    PIX_FMT_10BIT_HW,
    PIX_FMT_10BIT_SW,
)

_EIGHT_BIT_ONLY_HW_CODECS: tuple[str, ...] = (
    'h264_nvenc',
    'h264_amf',
    'h264_qsv',
    'h264_videotoolbox',
)

_NVENC_PRESET_MAP: dict[str, str] = {
    'ultrafast': 'p1',
    'superfast': 'p1',
    'veryfast': 'p2',
    'faster': 'p3',
    'fast': 'p4',
    'medium': 'p7',
    'slow': 'p7',
    'slower': 'p7',
    'veryslow': 'p7',
}


def _probe_encoder_candidates(
    candidates: list[tuple[str, str | None]],
    fallback: str,
    ffmpeg_bin: str = 'ffmpeg',
) -> str:
    """Probe candidate encoders with a minimal 1-frame FFmpeg test.

    Args:
        candidates: List of (codec_name, optional_pix_fmt) tuples to test.
        fallback: Software encoder name to return if all candidates fail.
        ffmpeg_bin: Executable name or filesystem path for FFmpeg.

    Returns:
        First working candidate codec name, or fallback.
    """
    for candidate, pix_fmt in candidates:
        try:
            cmd = [
                ffmpeg_bin,
                '-hide_banner',
                '-f',
                'lavfi',
                '-i',
                'color=c=black:s=64x64',
                '-frames:v',
                '1',
                '-c:v',
                candidate,
            ]
            if pix_fmt:
                cmd.extend(['-pix_fmt', pix_fmt])
            cmd.extend(['-f', 'null', '-'])
            subprocess.run(
                cmd,
                stdout=subprocess.DEVNULL,
                stderr=subprocess.DEVNULL,
                timeout=5.0,
                check=True,
            )
            return candidate
        except (subprocess.SubprocessError, FileNotFoundError):
            continue
    return fallback


def get_best_h264_encoder(ffmpeg_bin: str = 'ffmpeg') -> str:
    """Detects and returns the best available H.264 encoder on the system.

    Probes hardware-accelerated encoders in order (NVENC, AMF, QSV,
    VideoToolbox) by running a minimal 1-frame test through the given FFmpeg
    binary, and falls back to software libx264 if no hardware encoder is
    functional.

    Args:
        ffmpeg_bin: Executable name or filesystem path for FFmpeg.

    Returns:
        The selected video encoder codec name.
    """
    candidates: list[tuple[str, str | None]] = [
        ('h264_nvenc', None),
        ('h264_amf', None),
        ('h264_qsv', None),
        ('h264_videotoolbox', None),
    ]
    return _probe_encoder_candidates(
        candidates=candidates,
        fallback='libx264',
        ffmpeg_bin=ffmpeg_bin,
    )


def get_best_10bit_encoder(ffmpeg_bin: str = 'ffmpeg') -> str:
    """Detects and returns the best available 10-bit HEVC encoder.

    Probes 10-bit hardware-accelerated HEVC encoders in order (NVENC, AMF, QSV,
    VideoToolbox) with a 10-bit pixel format test, and falls back to software
    libx265 if no 10-bit hardware encoder is functional.

    Args:
        ffmpeg_bin: Executable name or filesystem path for FFmpeg.

    Returns:
        The selected 10-bit video encoder codec name.
    """
    candidates: list[tuple[str, str | None]] = [
        ('hevc_nvenc', PIX_FMT_10BIT_HW),
        ('hevc_amf', PIX_FMT_10BIT_HW),
        ('hevc_qsv', PIX_FMT_10BIT_HW),
        ('hevc_videotoolbox', PIX_FMT_10BIT_SW),
    ]
    return _probe_encoder_candidates(
        candidates=candidates,
        fallback='libx265',
        ffmpeg_bin=ffmpeg_bin,
    )


def select_output_pix_fmt(codec: str, is_10bit: bool) -> str:
    """Select the optimal output pixel format for the codec and bit depth.

    Args:
        codec: Target FFmpeg video encoder codec name.
        is_10bit: Whether the source video is 10-bit (or higher).

    Returns:
        FFmpeg pixel format string (e.g. 'yuv420p', 'p010le', 'yuv420p10le').
    """
    if not is_10bit or codec in _EIGHT_BIT_ONLY_HW_CODECS:
        return PIX_FMT_8BIT
    if codec.endswith(('_nvenc', '_amf', '_qsv')):
        return PIX_FMT_10BIT_HW
    return PIX_FMT_10BIT_SW


def get_encoder_details(encoder: str) -> str:
    """Returns a user-friendly description of the video encoder capabilities.

    Identifies whether the encoder is GPU-assisted or CPU-only.

    Args:
        encoder: The name of the video encoder codec.

    Returns:
        Human-readable hardware acceleration details string.
    """
    gpu_map = {
        'h264_nvenc': 'GPU-assisted (NVIDIA NVENC)',
        'h264_amf': 'GPU-assisted (AMD AMF)',
        'h264_qsv': 'GPU-assisted (Intel Quick Sync Video)',
        'h264_videotoolbox': 'GPU-assisted (Apple VideoToolbox)',
        'hevc_nvenc': 'GPU-assisted (NVIDIA NVENC HEVC)',
        'hevc_amf': 'GPU-assisted (AMD AMF HEVC)',
        'hevc_qsv': 'GPU-assisted (Intel QSV HEVC)',
        'hevc_videotoolbox': 'GPU-assisted (Apple VideoToolbox HEVC)',
        'vp9_nvenc': 'GPU-assisted (NVIDIA NVENC VP9)',
        'vp9_qsv': 'GPU-assisted (Intel QSV VP9)',
    }
    if encoder in gpu_map:
        return gpu_map[encoder]
    gpu_suffixes = (
        '_nvenc',
        '_amf',
        '_qsv',
        '_videotoolbox',
    )
    if any(suffix in encoder for suffix in gpu_suffixes):
        return 'GPU-assisted'
    return 'CPU-only'


def _map_nvenc_preset(preset: str) -> str:
    """Map generic x264-style preset names to NVENC p1-p7 presets.

    Args:
        preset: Input preset string.

    Returns:
        NVENC-compatible preset string, defaulting generic presets to high
        quality.
    """
    return _NVENC_PRESET_MAP.get(preset.lower(), preset)


def build_encoder_quality_args(
    codec: str,
    crf: int,
    preset: str,
    is_10bit: bool = False,
) -> list[str]:
    """Constructs codec-specific quality and preset command arguments.

    Maps constant rate factor and preset values to the highest-quality
    arguments depending on the chosen hardware or software video encoder. For
    NVENC, configures constant-quality VBR with full-resolution multipass,
    spatial AQ, and lookahead while respecting Pascal-era HEVC constraints.

    Args:
        codec: The video encoder codec name.
        crf: Quality factor integer (lower means higher quality).
        preset: Encoding speed/quality preset string.
        is_10bit: Whether the output is 10-bit.

    Returns:
        Command line arguments for FFmpeg video encoding.
    """
    args = ['-c:v', codec]
    if 'nvenc' in codec:
        nvenc_preset = _map_nvenc_preset(preset)
        args.extend(
            [
                '-preset',
                nvenc_preset,
                '-tune',
                'hq',
                '-rc',
                'vbr',
                '-cq',
                str(crf),
                '-b:v',
                '0',
                '-multipass',
                'fullres',
                '-spatial_aq',
                '1',
                '-rc-lookahead',
                str(NVENC_LOOKAHEAD_FRAMES),
            ]
        )
        if 'h264' in codec:
            args.extend(
                [
                    '-temporal_aq',
                    '1',
                    '-b_ref_mode',
                    'middle',
                    '-profile:v',
                    'high',
                ]
            )
        elif 'hevc' in codec:
            args.extend(
                [
                    '-profile:v',
                    'main10' if is_10bit else 'main',
                ]
            )
    elif 'qsv' in codec:
        args.extend(['-global_quality', str(crf), '-preset', preset])
    elif 'amf' in codec:
        args.extend(
            [
                '-rc',
                'cqp',
                '-qp_i',
                str(crf),
                '-qp_p',
                str(crf),
                '-quality',
                preset,
            ]
        )
    elif 'videotoolbox' in codec:
        args.extend(['-q:v', str(crf)])
    else:
        args.extend(['-crf', str(crf), '-preset', preset])
    return args
