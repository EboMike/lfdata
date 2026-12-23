"""HUD video merging module for lfdata.

This module provides functionality to combine base video (such as single or
dual sequential GoPro footage) with HUD color and alpha mask overlay videos,
handling concatenation, resolution scaling, duration synchronization, and
audio/video fade-out.

Usage example:
    from pathlib import Path
    from lfdata.video.hud_merger import HudMerger, HudMergeOptions

    options = HudMergeOptions(
        gopro_path=Path('gopro.mp4'),
        hud_path=Path('hud.mp4'),
        hud_alpha_path=Path('hud_alpha.mp4'),
        output_path=Path('merged.mp4'),
        gopro_2_path=Path('gopro2.mp4'),
    )
    merger = HudMerger()
    merger.merge(options)
"""

from __future__ import annotations

import json
import shlex
import subprocess
from dataclasses import dataclass
from pathlib import Path

from lfdata.model.constants.time import MS_PER_SECOND
from lfdata.video.constants import (
    DEFAULT_HUD_MERGE_AUDIO_BITRATE,
    DEFAULT_HUD_MERGE_CRF,
    DEFAULT_HUD_MERGE_FADE_DURATION_MS,
    DEFAULT_HUD_MERGE_PRESET,
    PIX_FMT_8BIT,
)
from lfdata.video.encoder import (
    build_encoder_quality_args,
    get_best_10bit_encoder,
    get_best_h264_encoder,
    get_encoder_details,
    select_output_pix_fmt,
)

_HIGH_BIT_DEPTH_MARKERS: tuple[str, ...] = (
    '10le',
    '10be',
    'p010',
    'p210',
    'p410',
    '12le',
    '12be',
    '16le',
    '16be',
    'p016',
)

_FASTSTART_EXTENSIONS: tuple[str, ...] = ('.mp4', '.mov', '.m4v')

_ASPECT_RATIO_TOLERANCE: float = 0.01

VideoResolution = tuple[int, int]


@dataclass
class VideoMetadata:
    """Stores metadata probed from a video container and streams.

    Public attributes:
        width: Video width in pixels.
        height: Video height in pixels.
        duration_ms: Duration in milliseconds.
        has_audio: True if the file contains an audio stream.
        pix_fmt: Pixel format of the primary video stream.
    """

    width: int
    height: int
    duration_ms: int
    has_audio: bool
    pix_fmt: str = PIX_FMT_8BIT

    @property
    def is_10bit(self) -> bool:
        """Return True if the video stream uses a 10-bit or deeper format.

        Returns:
            True when pix_fmt indicates >8-bit color depth, False otherwise.
        """
        fmt = self.pix_fmt.lower()
        return any(marker in fmt for marker in _HIGH_BIT_DEPTH_MARKERS)


@dataclass
class HudMergeOptions:
    """Configuration options for merging HUD and base videos.

    Public attributes:
        gopro_path: Path to the base video file, or list of paths.
        hud_path: Path to the color HUD video file.
        hud_alpha_path: Path to the alpha mask HUD video file.
        output_path: Path to the output video file.
        fade_duration_ms: Duration of fade out in milliseconds.
        crf: Constant rate factor for libx264 encoding.
        preset: Encoding preset for libx264.
        overwrite: Whether to overwrite existing output files.
        lut_path: Path to a 3D LUT (.cube) file to apply to the GoPro video.
        start_ms: Start offset in milliseconds for the base GoPro video.
        hud_start_ms: Start offset in milliseconds for the HUD overlay videos.
        duration_ms: Optional maximum duration in milliseconds for output.
        ffmpeg_parameters: Additional parameters to pass to FFmpeg.
        gopro_2_path: Optional path to a second base GoPro video file.
        codec: Optional explicit video encoder codec name.
        output_resolution: Optional explicit (width, height) output resolution.
        gopro_paths: List of all base GoPro video paths to concatenate.
    """

    gopro_path: Path | list[Path]
    hud_path: Path
    hud_alpha_path: Path
    output_path: Path
    fade_duration_ms: int = DEFAULT_HUD_MERGE_FADE_DURATION_MS
    crf: int = DEFAULT_HUD_MERGE_CRF
    preset: str = DEFAULT_HUD_MERGE_PRESET
    overwrite: bool = True
    lut_path: Path | None = None
    start_ms: int = 0
    hud_start_ms: int = 0
    duration_ms: int | None = None
    ffmpeg_parameters: str | list[str] | None = None
    gopro_2_path: Path | None = None
    codec: str | None = None
    output_resolution: VideoResolution | None = None

    @property
    def gopro_paths(self) -> list[Path]:
        """Returns the list of base GoPro video paths to concatenate.

        Returns:
            List of Path objects for all configured base video files.
        """
        paths: list[Path] = []
        if isinstance(self.gopro_path, list):
            paths.extend(self.gopro_path)
        else:
            paths.append(self.gopro_path)
        if self.gopro_2_path and self.gopro_2_path not in paths:
            paths.append(self.gopro_2_path)
        return paths


class HudMerger:
    """Merges a base video with color and alpha HUD overlays using FFmpeg.

    Probes video metadata, calculates synchronized durations, generates
    composite filtergraphs with scaling, concatenation, and fade-outs, and
    executes FFmpeg.

    Public attributes:
        ffprobe_bin: Name or path of the ffprobe executable.
        ffmpeg_bin: Name or path of the ffmpeg executable.
    """

    ffprobe_bin: str
    ffmpeg_bin: str
    _best_encoder: str | None
    _best_10bit_encoder: str | None

    def __init__(
        self,
        ffprobe_bin: str = 'ffprobe',
        ffmpeg_bin: str = 'ffmpeg',
    ) -> None:
        """Initialize the HudMerger instance.

        Args:
            ffprobe_bin: Executable name or path for ffprobe.
            ffmpeg_bin: Executable name or path for ffmpeg.
        """
        self.ffprobe_bin = ffprobe_bin
        self.ffmpeg_bin = ffmpeg_bin
        self._best_encoder = None
        self._best_10bit_encoder = None

    def probe_video(self, file_path: Path) -> VideoMetadata:
        """Probe a video file to retrieve dimensions, duration, and audio.

        Args:
            file_path: Path to the media file to probe.

        Returns:
            VideoMetadata containing probed attributes.

        Raises:
            FileNotFoundError: If the specified video file does not exist.
            RuntimeError: If ffprobe fails or output cannot be parsed.
        """
        if not file_path.exists():
            raise FileNotFoundError(f'Video file not found: {file_path}')

        cmd = [
            self.ffprobe_bin,
            '-v',
            'error',
            '-show_entries',
            'stream=codec_type,width,height,duration,pix_fmt',
            '-show_entries',
            'format=duration',
            '-of',
            'json',
            str(file_path),
        ]

        try:
            result = subprocess.run(
                cmd,
                capture_output=True,
                text=True,
                check=True,
            )
        except (subprocess.CalledProcessError, FileNotFoundError) as e:
            raise RuntimeError(
                f'Failed to probe video file {file_path}: {e}'
            ) from e

        return self._parse_probe_json(raw_json=result.stdout)

    def _parse_probe_json(self, raw_json: str) -> VideoMetadata:
        """Parse the JSON output from ffprobe into a VideoMetadata object.

        Args:
            raw_json: Raw JSON string from ffprobe.

        Returns:
            Parsed VideoMetadata instance.

        Raises:
            RuntimeError: If no valid video stream is found in the probe data.
        """
        try:
            data = json.loads(raw_json)
        except json.JSONDecodeError as e:
            raise RuntimeError(f'Invalid ffprobe JSON output: {e}') from e

        streams = data.get('streams', [])
        format_info = data.get('format', {})

        video_stream: dict | None = None
        has_audio = False

        for stream in streams:
            codec_type = stream.get('codec_type')
            if codec_type == 'video' and video_stream is None:
                video_stream = stream
            elif codec_type == 'audio':
                has_audio = True

        if not video_stream:
            raise RuntimeError('No video stream found in probe output.')

        width = int(video_stream.get('width', 0))
        height = int(video_stream.get('height', 0))
        pix_fmt = str(video_stream.get('pix_fmt') or PIX_FMT_8BIT)
        duration_ms = self._extract_duration_ms(
            stream_info=video_stream,
            format_info=format_info,
        )

        return VideoMetadata(
            width=width,
            height=height,
            duration_ms=duration_ms,
            has_audio=has_audio,
            pix_fmt=pix_fmt,
        )

    def _extract_duration_ms(
        self,
        stream_info: dict,
        format_info: dict,
    ) -> int:
        """Extract video duration in milliseconds from stream or format data.

        Args:
            stream_info: Video stream dictionary from ffprobe.
            format_info: Container format dictionary from ffprobe.

        Returns:
            Duration in milliseconds.
        """
        duration_str = stream_info.get('duration')
        if not duration_str or duration_str == 'N/A':
            duration_str = format_info.get('duration')

        if not duration_str or duration_str == 'N/A':
            return 0

        try:
            duration_sec = float(duration_str)
            return int(round(duration_sec * 1000.0))
        except (ValueError, TypeError):
            return 0

    def calculate_sync_parameters(
        self,
        gopro_duration_ms: int,
        hud_duration_ms: int,
        requested_fade_duration_ms: int,
        start_ms: int = 0,
        hud_start_ms: int = 0,
        duration_ms: int | None = None,
    ) -> tuple[int, int, int]:
        """Calculate effective final duration, fade duration, and fade start.

        The HUD video duration (minus hud_start_ms, optionally capped by
        duration_ms) is authoritative for the final output duration. If the
        GoPro video is shorter, fade parameters apply to the end of the GoPro
        footage before padding with black frames.

        Args:
            gopro_duration_ms: Duration of GoPro video in ms.
            hud_duration_ms: Duration of HUD video in ms.
            requested_fade_duration_ms: Requested fade out duration in ms.
            start_ms: Start offset in milliseconds for the GoPro video.
            hud_start_ms: Start offset in milliseconds for the HUD video.
            duration_ms: Optional maximum duration in milliseconds.

        Returns:
            Tuple of (final_duration_ms, fade_duration_ms, fade_start_ms).
        """
        effective_hud_ms = max(0, hud_duration_ms - max(0, hud_start_ms))
        if duration_ms is not None:
            final_duration_ms = min(effective_hud_ms, max(0, duration_ms))
        else:
            final_duration_ms = effective_hud_ms
        effective_gopro_duration_ms = max(0, gopro_duration_ms - start_ms)
        gopro_active_ms = min(effective_gopro_duration_ms, final_duration_ms)
        fade_duration_ms = min(requested_fade_duration_ms, gopro_active_ms)
        fade_start_ms = max(0, gopro_active_ms - fade_duration_ms)
        return final_duration_ms, fade_duration_ms, fade_start_ms

    def _escape_filter_path(self, path: Path) -> str:
        """Escape a filesystem path for inclusion in FFmpeg filter expressions.

        Replaces backslashes with forward slashes and escapes colons and single
        quotes which have syntactic meaning in FFmpeg filtergraphs.

        Args:
            path: Path to escape.

        Returns:
            Escaped path string suitable for FFmpeg filter value.
        """
        escaped = path.as_posix()
        escaped = escaped.replace('\\', '/')
        escaped = escaped.replace(':', r'\:')
        escaped = escaped.replace("'", r'\'')
        return escaped

    def _build_concat_filter(
        self,
        metas: list[VideoMetadata],
    ) -> tuple[list[str], str, str, bool]:
        """Build concat filter expressions if multiple base videos exist.

        Args:
            metas: List of VideoMetadata for base videos.

        Returns:
            Tuple of (filter_lines, base_video_stream, base_audio_stream,
            has_audio).
        """
        num_videos = len(metas)
        if num_videos == 1:
            return [], '[0:v]', '[0:a]', metas[0].has_audio

        all_have_audio = all(m.has_audio for m in metas)
        filters: list[str] = []
        if all_have_audio:
            inputs = ''.join(f'[{i}:v][{i}:a]' for i in range(num_videos))
            concat_line = (
                f'{inputs}concat=n={num_videos}:v=1:a=1'
                '[gopro_raw_v][gopro_raw_a]'
            )
            filters.append(concat_line)
            return filters, '[gopro_raw_v]', '[gopro_raw_a]', True

        inputs = ''.join(f'[{i}:v]' for i in range(num_videos))
        filters.append(f'{inputs}concat=n={num_videos}:v=1:a=0[gopro_raw_v]')
        return filters, '[gopro_raw_v]', '[0:a]', metas[0].has_audio

    def _has_same_aspect_ratio(
        self,
        first: VideoResolution,
        second: VideoResolution,
    ) -> bool:
        """Return True if two resolutions share the same aspect ratio.

        Args:
            first: First (width, height) resolution pair.
            second: Second (width, height) resolution pair.

        Returns:
            True when aspect ratios match within tolerance or dimensions are
            non-positive.
        """
        if first[0] <= 0 or first[1] <= 0 or second[0] <= 0 or second[1] <= 0:
            return True
        first_ar = first[0] / first[1]
        second_ar = second[0] / second[1]
        return abs(first_ar - second_ar) <= _ASPECT_RATIO_TOLERANCE

    def _resolve_output_resolution(
        self,
        primary_meta: VideoMetadata,
        hud_meta: VideoMetadata,
        output_resolution: VideoResolution | None = None,
    ) -> VideoResolution:
        """Determine the target output resolution for the merged video.

        Uses output_resolution when explicitly specified. Otherwise uses the
        GoPro resolution if both videos share the same aspect ratio (preserving
        higher-res base footage), or the HUD resolution when aspect ratios
        differ so the base video is cropped to fit the HUD layout.

        Args:
            primary_meta: Metadata of the primary base GoPro video.
            hud_meta: Metadata of the HUD color video.
            output_resolution: Optional explicit (width, height) target.

        Returns:
            Target (width, height) tuple for the merged output video.

        Raises:
            ValueError: If output_resolution has non-positive dimensions.
        """
        if output_resolution is not None:
            if output_resolution[0] <= 0 or output_resolution[1] <= 0:
                raise ValueError(
                    'Output resolution dimensions must be positive.'
                )
            return output_resolution

        gopro_res = (primary_meta.width, primary_meta.height)
        hud_res = (hud_meta.width, hud_meta.height)
        if self._has_same_aspect_ratio(first=gopro_res, second=hud_res):
            return gopro_res
        return hud_res

    def _build_gopro_resize_filters(
        self,
        primary_meta: VideoMetadata,
        target_resolution: VideoResolution,
    ) -> list[str]:
        """Build aspect-preserving scale and center-crop filters for GoPro.

        Scales the base video so both dimensions are at least as large as
        target_resolution while preserving aspect ratio, then center-crops to
        the exact target dimensions.

        Args:
            primary_meta: Metadata of the primary base GoPro video.
            target_resolution: Target output (width, height) tuple.

        Returns:
            List of FFmpeg filter strings, or empty list if no resize needed.
        """
        target_w, target_h = target_resolution
        if target_w <= 0 or target_h <= 0:
            return []
        if primary_meta.width == target_w and primary_meta.height == target_h:
            return []

        return [
            f'scale={target_w}:{target_h}:'
            'force_original_aspect_ratio=increase:'
            'force_divisible_by=2:flags=lanczos',
            f'crop={target_w}:{target_h}:(iw-{target_w})/2:(ih-{target_h})/2',
            'setsar=1',
        ]

    def _build_gopro_filters(
        self,
        start_ms: int,
        fade_start_ms: int,
        fade_duration_ms: int,
        effective_duration_ms: int,
        final_duration_ms: int,
        lut_path: Path | None = None,
        video_filters: list[str] | None = None,
        resize_filters: list[str] | None = None,
    ) -> list[str]:
        """Build filter operations to apply to the base GoPro video stream.

        Applies trimming first, followed by any user video filters (such as
        denoising), optional 3D LUT color grading, aspect-preserving resize
        and crop, fade-out, and black padding. Applying user video filters here
        keeps the HUD overlay crisp.

        Args:
            start_ms: Start offset in milliseconds.
            fade_start_ms: Time in milliseconds when fade out begins.
            fade_duration_ms: Duration in milliseconds for fade out.
            effective_duration_ms: Duration of active base video in ms.
            final_duration_ms: Total duration of final output in ms.
            lut_path: Optional path to a 3D LUT (.cube) file.
            video_filters: Optional video filters to apply to the GoPro stream.
            resize_filters: Optional scale/crop filters for target resolution.

        Returns:
            List of filter strings to apply to the video stream.
        """
        filters: list[str] = []
        fade_dur_s = fade_duration_ms / MS_PER_SECOND
        fade_st_s = fade_start_ms / MS_PER_SECOND
        gopro_active_s = (fade_start_ms + fade_duration_ms) / MS_PER_SECOND
        start_s = start_ms / MS_PER_SECOND

        if start_ms > 0:
            filters.append(
                f'trim=start={start_s:.3f}:duration={gopro_active_s:.3f},'
                'setpts=PTS-STARTPTS'
            )
        else:
            filters.append(f'trim=duration={gopro_active_s:.3f}')

        if video_filters:
            filters.extend(video_filters)

        if lut_path:
            escaped_lut = self._escape_filter_path(path=lut_path)
            filters.append(f"lut3d=file='{escaped_lut}'")

        if resize_filters:
            filters.extend(resize_filters)

        filters.append(f'fade=t=out:st={fade_st_s:.3f}:d={fade_dur_s:.3f}')

        if effective_duration_ms < final_duration_ms:
            pad_dur_s = (final_duration_ms - effective_duration_ms) / 1000.0
            filters.append(
                f'tpad=stop_mode=add:color=black:stop_duration={pad_dur_s:.3f}'
            )
        return filters

    def _build_hud_scale_expr(
        self,
        hud_meta: VideoMetadata,
        target_resolution: VideoResolution,
    ) -> str:
        """Build the FFmpeg scale expression for a HUD stream.

        Uses direct Lanczos scaling when aspect ratios match, or fit-and-pad
        with black background when aspect ratios differ so HUD elements are
        never stretched or clipped.

        Args:
            hud_meta: Metadata of the HUD video stream.
            target_resolution: Target output (width, height) tuple.

        Returns:
            FFmpeg filter chain string for scaling the HUD stream.
        """
        target_w, target_h = target_resolution
        if self._has_same_aspect_ratio(
            first=(hud_meta.width, hud_meta.height),
            second=target_resolution,
        ):
            return f'scale={target_w}:{target_h}:flags=lanczos'

        return (
            f'scale={target_w}:{target_h}:'
            'force_original_aspect_ratio=decrease:'
            'force_divisible_by=2:flags=lanczos,'
            f'pad={target_w}:{target_h}:(ow-iw)/2:(oh-ih)/2:black,'
            'setsar=1'
        )

    def _build_hud_overlay_filters(
        self,
        primary_meta: VideoMetadata,
        hud_meta: VideoMetadata,
        hud_idx: int,
        alpha_idx: int,
        final_duration_ms: int,
        is_10bit: bool = False,
        hud_start_ms: int = 0,
        target_resolution: VideoResolution | None = None,
    ) -> list[str]:
        """Build scaling and alphamerge overlay filters for HUD streams.

        Args:
            primary_meta: Metadata of the primary base video.
            hud_meta: Metadata of the HUD color video.
            hud_idx: Stream index for the HUD color video input.
            alpha_idx: Stream index for the HUD alpha mask video input.
            final_duration_ms: Final total video duration in milliseconds.
            is_10bit: Whether the base video is 10-bit (preserves 10-bit
                precision through the overlay filter).
            hud_start_ms: Optional start offset in ms for the HUD streams.
            target_resolution: Optional target (width, height) resolution.

        Returns:
            List of filter strings for HUD overlay and final video trimming.
        """
        filters: list[str] = []
        target_w, target_h = target_resolution or (
            primary_meta.width,
            primary_meta.height,
        )
        diff_res = hud_meta.width != target_w or hud_meta.height != target_h
        hud_trim = ''
        if hud_start_ms > 0:
            hud_start_s = hud_start_ms / MS_PER_SECOND
            hud_trim = f'trim=start={hud_start_s:.3f},setpts=PTS-STARTPTS'

        if diff_res:
            hud_prefix = f'{hud_trim},' if hud_trim else ''
            scale_expr = self._build_hud_scale_expr(
                hud_meta=hud_meta,
                target_resolution=(target_w, target_h),
            )
            filters.append(f'[{hud_idx}:v]{hud_prefix}{scale_expr}[hud_sc]')
            filters.append(f'[{alpha_idx}:v]{hud_prefix}{scale_expr}[alpha_sc]')
            filters.append('[hud_sc][alpha_sc]alphamerge[ovr]')
        elif hud_trim:
            filters.append(f'[{hud_idx}:v]{hud_trim}[hud_tr]')
            filters.append(f'[{alpha_idx}:v]{hud_trim}[alpha_tr]')
            filters.append('[hud_tr][alpha_tr]alphamerge[ovr]')
        else:
            filters.append(f'[{hud_idx}:v][{alpha_idx}:v]alphamerge[ovr]')

        overlay_opts = (
            'shortest=0:format=yuv420p10' if is_10bit else 'shortest=0'
        )
        filters.append(f'[gopro_v][ovr]overlay={overlay_opts}[merged_v]')
        final_s = final_duration_ms / MS_PER_SECOND
        filters.append(f'[merged_v]trim=duration={final_s:.3f}[outv]')
        return filters

    def _build_audio_filter(
        self,
        base_a: str,
        start_ms: int,
        fade_start_ms: int,
        fade_duration_ms: int,
    ) -> str:
        """Build audio trim, PTS reset, and fade-out filter expressions.

        Args:
            base_a: Stream label for the input audio stream.
            start_ms: Start offset in milliseconds.
            fade_start_ms: Time in milliseconds when audio fade out begins.
            fade_duration_ms: Duration in milliseconds for fade out.

        Returns:
            Formatted audio filter string.
        """
        fade_dur_s = fade_duration_ms / MS_PER_SECOND
        fade_st_s = fade_start_ms / MS_PER_SECOND
        gopro_active_s = (fade_start_ms + fade_duration_ms) / MS_PER_SECOND
        start_s = start_ms / MS_PER_SECOND

        if start_ms > 0:
            return (
                f'{base_a}atrim=start={start_s:.3f}:'
                f'duration={gopro_active_s:.3f},'
                'asetpts=PTS-STARTPTS,'
                f'afade=t=out:st={fade_st_s:.3f}:d={fade_dur_s:.3f}[outa]'
            )
        return (
            f'{base_a}atrim=duration={gopro_active_s:.3f},'
            f'afade=t=out:st={fade_st_s:.3f}:d={fade_dur_s:.3f}[outa]'
        )

    def build_filter_complex(
        self,
        gopro_meta: VideoMetadata | list[VideoMetadata],
        hud_meta: VideoMetadata,
        final_duration_ms: int,
        fade_duration_ms: int,
        fade_start_ms: int,
        lut_path: Path | None = None,
        start_ms: int = 0,
        video_filters: list[str] | None = None,
        hud_start_ms: int = 0,
        output_resolution: VideoResolution | None = None,
    ) -> str:
        """Build the FFmpeg filter_complex graph string.

        Args:
            gopro_meta: Probed GoPro metadata or list of metadata objects.
            hud_meta: Probed HUD video metadata.
            final_duration_ms: Total duration of final output in ms.
            fade_duration_ms: Duration of fade out in ms.
            fade_start_ms: Start time for fade out in ms.
            lut_path: Optional path to a 3D LUT (.cube) file for GoPro video.
            start_ms: Start offset in milliseconds for the GoPro video.
            video_filters: Optional video filters to apply to the GoPro stream.
            hud_start_ms: Start offset in milliseconds for the HUD streams.
            output_resolution: Optional explicit (width, height) resolution.

        Returns:
            FFmpeg filter complex string.
        """
        metas = gopro_meta if isinstance(gopro_meta, list) else [gopro_meta]
        total_gopro_ms = sum(m.duration_ms for m in metas)
        effective_gopro_ms = max(0, total_gopro_ms - start_ms)
        is_10bit = any(m.is_10bit for m in metas)
        target_resolution = self._resolve_output_resolution(
            primary_meta=metas[0],
            hud_meta=hud_meta,
            output_resolution=output_resolution,
        )
        resize_filters = self._build_gopro_resize_filters(
            primary_meta=metas[0],
            target_resolution=target_resolution,
        )

        filters: list[str] = []
        concat_lines, base_v, base_a, has_audio = self._build_concat_filter(
            metas=metas
        )
        filters.extend(concat_lines)

        gopro_ops = self._build_gopro_filters(
            start_ms=start_ms,
            fade_start_ms=fade_start_ms,
            fade_duration_ms=fade_duration_ms,
            effective_duration_ms=effective_gopro_ms,
            final_duration_ms=final_duration_ms,
            lut_path=lut_path,
            video_filters=video_filters,
            resize_filters=resize_filters,
        )
        filters.append(f'{base_v}{",".join(gopro_ops)}[gopro_v]')

        hud_idx = len(metas)
        alpha_idx = len(metas) + 1
        hud_ops = self._build_hud_overlay_filters(
            primary_meta=metas[0],
            hud_meta=hud_meta,
            hud_idx=hud_idx,
            alpha_idx=alpha_idx,
            final_duration_ms=final_duration_ms,
            is_10bit=is_10bit,
            hud_start_ms=hud_start_ms,
            target_resolution=target_resolution,
        )
        filters.extend(hud_ops)

        if has_audio:
            afilt = self._build_audio_filter(
                base_a=base_a,
                start_ms=start_ms,
                fade_start_ms=fade_start_ms,
                fade_duration_ms=fade_duration_ms,
            )
            filters.append(afilt)

        return ';'.join(filters)

    def _extract_filter_parameters(
        self,
        ffmpeg_parameters: str | list[str] | None,
    ) -> tuple[list[str], list[str], list[str]]:
        """Extract -vf/-af filter arguments from extra FFmpeg parameters.

        FFmpeg forbids combining -vf, -af, or -filter with -filter_complex for
        the same output stream, so those filter chains must be folded into the
        complex filtergraph instead.

        Args:
            ffmpeg_parameters: Raw FFmpeg parameters as a string or arg list.

        Returns:
            Tuple of (video_filters, audio_filters, remaining_args).
        """
        if not ffmpeg_parameters:
            return ([], [], [])

        tokens = (
            shlex.split(ffmpeg_parameters)
            if isinstance(ffmpeg_parameters, str)
            else list(ffmpeg_parameters)
        )
        video_flags = ('-vf', '-filter:v', '-filter:v:0', '-filter')
        audio_flags = ('-af', '-filter:a', '-filter:a:0')

        video_filters: list[str] = []
        audio_filters: list[str] = []
        remaining_args: list[str] = []

        idx = 0
        while idx < len(tokens):
            token = tokens[idx]
            if token in video_flags and idx + 1 < len(tokens):
                val = tokens[idx + 1].strip()
                if val:
                    video_filters.append(val)
                idx += 2
                continue
            if token in audio_flags and idx + 1 < len(tokens):
                val = tokens[idx + 1].strip()
                if val:
                    audio_filters.append(val)
                idx += 2
                continue
            remaining_args.append(token)
            idx += 1

        return (video_filters, audio_filters, remaining_args)

    def _append_output_filters(
        self,
        filter_complex: str,
        video_filters: list[str],
        audio_filters: list[str],
        has_audio: bool,
    ) -> str:
        """Append extracted video/audio filters to [outv]/[outa] streams.

        Args:
            filter_complex: Base FFmpeg filter_complex graph string.
            video_filters: Video filter expressions to apply to [outv].
            audio_filters: Audio filter expressions to apply to [outa].
            has_audio: Whether the filtergraph produces an [outa] stream.

        Returns:
            Updated filter_complex string with output filters appended.
        """
        result = filter_complex
        if video_filters:
            vf_expr = ','.join(video_filters)
            result = result.replace('[outv]', '[pre_outv]')
            result = f'{result};[pre_outv]{vf_expr}[outv]'

        if audio_filters and has_audio:
            af_expr = ','.join(audio_filters)
            result = result.replace('[outa]', '[pre_outa]')
            result = f'{result};[pre_outa]{af_expr}[outa]'

        return result

    def _has_flag(self, args: list[str], flags: tuple[str, ...]) -> bool:
        """Return True if any of the given CLI flags appear in args.

        Args:
            args: List of FFmpeg CLI argument tokens.
            flags: Flag names to check for.

        Returns:
            True if any flag is present in args.
        """
        return any(token in flags for token in args)

    def build_ffmpeg_command(
        self,
        options: HudMergeOptions,
        gopro_meta: VideoMetadata | list[VideoMetadata],
        hud_meta: VideoMetadata,
    ) -> list[str]:
        """Construct the complete FFmpeg command line arguments list.

        Args:
            options: Merge options configuration.
            gopro_meta: Probed GoPro metadata or list of metadata objects.
            hud_meta: Probed HUD metadata.

        Returns:
            List of command line argument strings for FFmpeg.
        """
        metas = gopro_meta if isinstance(gopro_meta, list) else [gopro_meta]
        total_duration_ms = sum(m.duration_ms for m in metas)
        is_10bit = any(m.is_10bit for m in metas)
        all_have_audio = (
            all(m.has_audio for m in metas)
            if len(metas) > 1
            else metas[0].has_audio
        )

        final_ms, fade_dur_ms, fade_st_ms = self.calculate_sync_parameters(
            gopro_duration_ms=total_duration_ms,
            hud_duration_ms=hud_meta.duration_ms,
            requested_fade_duration_ms=options.fade_duration_ms,
            start_ms=options.start_ms,
            hud_start_ms=options.hud_start_ms,
            duration_ms=options.duration_ms,
        )

        video_filters, audio_filters, extra_args = (
            self._extract_filter_parameters(
                ffmpeg_parameters=options.ffmpeg_parameters
            )
        )

        filter_complex = self.build_filter_complex(
            gopro_meta=gopro_meta,
            hud_meta=hud_meta,
            final_duration_ms=final_ms,
            fade_duration_ms=fade_dur_ms,
            fade_start_ms=fade_st_ms,
            lut_path=options.lut_path,
            start_ms=options.start_ms,
            video_filters=video_filters,
            hud_start_ms=options.hud_start_ms,
            output_resolution=options.output_resolution,
        )
        filter_complex = self._append_output_filters(
            filter_complex=filter_complex,
            video_filters=[],
            audio_filters=audio_filters,
            has_audio=all_have_audio,
        )

        cmd: list[str] = [
            self.ffmpeg_bin,
            '-y' if options.overwrite else '-n',
        ]
        for path in options.gopro_paths:
            cmd.extend(['-i', str(path)])
        cmd.extend(
            [
                '-i',
                str(options.hud_path),
                '-i',
                str(options.hud_alpha_path),
                '-filter_complex',
                filter_complex,
                '-map',
                '[outv]',
            ]
        )

        if all_have_audio:
            cmd.extend(
                [
                    '-map',
                    '[outa]',
                    '-c:a',
                    'aac',
                    '-b:a',
                    DEFAULT_HUD_MERGE_AUDIO_BITRATE,
                ]
            )

        has_codec_override = self._has_flag(
            args=extra_args, flags=('-c:v', '-vcodec')
        )
        has_pix_fmt_override = self._has_flag(
            args=extra_args, flags=('-pix_fmt',)
        )
        has_movflags_override = self._has_flag(
            args=extra_args, flags=('-movflags',)
        )

        if not has_codec_override:
            codec = options.codec or (
                self.get_best_10bit_encoder()
                if is_10bit
                else self.get_best_h264_encoder()
            )
            codec_args = build_encoder_quality_args(
                codec=codec,
                crf=options.crf,
                preset=options.preset,
                is_10bit=is_10bit,
            )
            cmd.extend(codec_args)
            if not has_pix_fmt_override:
                pix_fmt = select_output_pix_fmt(codec=codec, is_10bit=is_10bit)
                cmd.extend(['-pix_fmt', pix_fmt])
        elif not has_pix_fmt_override and not is_10bit:
            cmd.extend(['-pix_fmt', PIX_FMT_8BIT])

        if (
            not has_movflags_override
            and options.output_path.suffix.lower() in _FASTSTART_EXTENSIONS
        ):
            cmd.extend(['-movflags', '+faststart'])

        if extra_args:
            cmd.extend(extra_args)

        cmd.append(str(options.output_path))
        return cmd

    def get_best_h264_encoder(self) -> str:
        """Detects and returns the best available H.264 encoder on the system.

        Returns:
            Detected encoder codec name.
        """
        if self._best_encoder is None:
            self._best_encoder = get_best_h264_encoder(
                ffmpeg_bin=self.ffmpeg_bin
            )
        return self._best_encoder

    def get_best_10bit_encoder(self) -> str:
        """Detects and returns the best available 10-bit HEVC encoder.

        Returns:
            Detected 10-bit encoder codec name.
        """
        if self._best_10bit_encoder is None:
            self._best_10bit_encoder = get_best_10bit_encoder(
                ffmpeg_bin=self.ffmpeg_bin
            )
        return self._best_10bit_encoder

    def merge(self, options: HudMergeOptions) -> None:
        """Perform the complete HUD and base video merge process.

        Probes input videos, computes duration/fade sync, constructs FFmpeg
        arguments, and runs the FFmpeg process.

        Args:
            options: Configuration options for the merge.

        Raises:
            FileNotFoundError: If any input video file or LUT file is invalid
                or does not exist.
            RuntimeError: If FFmpeg execution encounters an error.
        """
        if options.lut_path and not options.lut_path.is_file():
            raise FileNotFoundError(f'LUT file not found: {options.lut_path}')

        gopro_metas = [
            self.probe_video(file_path=p) for p in options.gopro_paths
        ]
        hud_meta = self.probe_video(file_path=options.hud_path)
        is_10bit = any(m.is_10bit for m in gopro_metas)

        codec = options.codec or (
            self.get_best_10bit_encoder()
            if is_10bit
            else self.get_best_h264_encoder()
        )
        details = get_encoder_details(codec)
        bit_depth = '10-bit' if is_10bit else '8-bit'
        print(f'Using video encoder: {codec} ({details}, {bit_depth})')

        cmd = self.build_ffmpeg_command(
            options=options,
            gopro_meta=gopro_metas if len(gopro_metas) > 1 else gopro_metas[0],
            hud_meta=hud_meta,
        )

        options.output_path.parent.mkdir(parents=True, exist_ok=True)

        try:
            subprocess.run(cmd, check=True)
        except subprocess.CalledProcessError as e:
            raise RuntimeError(
                f'FFmpeg merge failed with code {e.returncode}'
            ) from e
