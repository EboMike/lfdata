"""Image preview and playback control panel for the LF data UI.

This module provides a GUI panel widget (`ImagePreview`) featuring frame
rendering controls, a timeline scrub slider, playback buttons, debounced
asynchronous frame updates, and an interactive PIL image preview canvas.

Usage example:
    from lfdata.ui.preview import ImagePreview

    preview = ImagePreview(parent=window, config_manager=cfg_mgr)
    preview.pack(fill='both', expand=True)
"""

import copy
import threading
import tkinter as tk
from tkinter import ttk
from typing import Callable
from PIL import Image, ImageOps, ImageTk

from lfdata.model.constants.time import MS_PER_SECOND, SECONDS_PER_MINUTE
from lfdata.ui.config_manager import UIConfigManager
from lfdata.ui.constants import (
    UI_MIN_MARGIN_PX,
    UI_OUTSIDE_BG_HEX,
    UI_OUTSIDE_BG_RGB,
    UI_PREVIEW_RENDER_BG_RGBA,
    UI_PREVIEW_TEXT_HEX,
    compute_fitted_rect,
    resolve_config_resolution,
)
from lfdata.ui.preview_renderer import PreviewRenderer
from lfdata.video.constants import (
    DEFAULT_EXTRA_FOOTAGE_MS,
    DEFAULT_FPS,
    DEFAULT_PREGAME_DELAY_MS,
)

DEFAULT_PREVIEW_WIDTH: int = 640
DEFAULT_PREVIEW_HEIGHT: int = 360


class ImagePreview(ttk.LabelFrame):
    """GUI widget displaying rendered frame previews and playback controls.

    Attributes:
        config_manager: UIConfigManager instance managing layout state.
        current_time_ms: Current timeline scrub position in milliseconds.
        on_time_changed_callback: Optional callback function triggered on scrub.
        on_player_changed_callback: Optional callback triggered on player change.
        renderer: PreviewRenderer instance managing caching and frame rendering.
        async_render: Whether to perform rendering on a background thread.
        last_rendered_image: Most recently rendered PIL Image instance.
    """

    def __init__(
        self,
        parent: tk.Widget,
        config_manager: UIConfigManager,
        on_time_changed_callback: Callable[[int], None] | None = None,
        on_player_changed_callback: Callable[[str], None] | None = None,
        preview_renderer: PreviewRenderer | None = None,
        async_render: bool = False,
    ) -> None:
        """Initializes the image preview panel.

        Args:
            parent: The parent tkinter widget.
            config_manager: The configuration manager instance.
            on_time_changed_callback: Optional timestamp change callback.
            on_player_changed_callback: Optional focus player change callback.
            preview_renderer: Optional PreviewRenderer instance.
            async_render: Whether to perform rendering on a background thread.
        """
        super().__init__(parent, text=' Rendered Preview ')
        self.config_manager = config_manager
        self.current_time_ms = 0
        self.max_time_ms = 100
        self.on_time_changed_callback = on_time_changed_callback
        self.on_player_changed_callback = on_player_changed_callback
        self.renderer = preview_renderer or PreviewRenderer()
        self.async_render = async_render

        self._debounce_timer_id: str | None = None
        self._render_generation: int = 0
        self.last_rendered_image: Image.Image | None = None
        self.last_rendered_bg_image: Image.Image | None = None

        self._create_widgets()

    def _create_widgets(self) -> None:
        """Creates control buttons, slider, and preview image widgets."""
        ctrl_frame = ttk.Frame(self)
        ctrl_frame.pack(fill='x', padx=5, pady=5)

        ttk.Label(ctrl_frame, text='Player Focus:').pack(side='left', padx=2)
        self.player_var = tk.StringVar(value='None')
        self.cmb_player = ttk.Combobox(
            ctrl_frame,
            textvariable=self.player_var,
            state='readonly',
            width=20,
        )
        self.cmb_player.pack(side='left', padx=5)
        self.cmb_player.bind('<<ComboboxSelected>>', self._on_player_changed)

        self.btn_refresh = ttk.Button(
            ctrl_frame, text='Refresh Preview', command=self.update_preview
        )
        self.btn_refresh.pack(side='right', padx=5)

        self.lbl_time = ttk.Label(ctrl_frame, text='ms (00:00)')
        self.lbl_time.pack(side='right', padx=(2, 10))

        self.time_ms_var = tk.StringVar(value='0')
        self.ent_time_ms = ttk.Entry(
            ctrl_frame, textvariable=self.time_ms_var, width=9
        )
        self.ent_time_ms.pack(side='right', padx=2)
        self.ent_time_ms.bind(
            '<Return>', lambda e: self._on_time_entry_commit()
        )
        self.ent_time_ms.bind(
            '<FocusOut>', lambda e: self._on_time_entry_commit()
        )

        ttk.Label(ctrl_frame, text='Time:').pack(side='right', padx=(5, 2))

        self.slider_var = tk.DoubleVar(value=0.0)
        self.slider = ttk.Scale(
            self,
            from_=0.0,
            to=100.0,
            orient='horizontal',
            variable=self.slider_var,
            command=self._on_slider_move,
        )
        self.slider.pack(fill='x', padx=10, pady=5)
        self.slider.bind('<ButtonRelease-1>', lambda e: self.update_preview())

        self._configure_preview_styles()

        self.img_frame = ttk.Frame(
            self,
            width=DEFAULT_PREVIEW_WIDTH,
            height=DEFAULT_PREVIEW_HEIGHT,
            style='Preview.TFrame',
            takefocus=True,
        )
        self.img_frame.pack(fill='both', expand=True, padx=5, pady=5)
        self.img_frame.pack_propagate(False)

        self.img_frame.bind('<Configure>', self._on_frame_configure)

        self.lbl_image = ttk.Label(
            self.img_frame,
            text='Please load a TDF file to enable preview.',
            anchor='center',
            style='Preview.TLabel',
            takefocus=True,
        )
        self.lbl_image.pack(fill='both', expand=True)

        self.img_frame.bind('<Button-1>', self._focus_preview_widget)
        self.lbl_image.bind('<Button-1>', self._focus_preview_widget)
        self.img_frame.bind('<Left>', lambda e: self.step_frame(delta=-1))
        self.img_frame.bind('<Right>', lambda e: self.step_frame(delta=1))
        self.lbl_image.bind('<Left>', lambda e: self.step_frame(delta=-1))
        self.lbl_image.bind('<Right>', lambda e: self.step_frame(delta=1))

    def _configure_preview_styles(self) -> None:
        """Configures dark gray backdrop styles for the preview panel."""
        if getattr(tk, '_default_root', None) is None:
            return
        try:
            style = ttk.Style()
            style.configure('Preview.TFrame', background=UI_OUTSIDE_BG_HEX)
            style.configure(
                'Preview.TLabel',
                background=UI_OUTSIDE_BG_HEX,
                foreground=UI_PREVIEW_TEXT_HEX,
            )
        except tk.TclError:
            pass

    def on_tdf_loaded(self) -> None:
        """Updates slider range and player dropdown options when TDF loads."""
        self.renderer.clear_cache()
        players = ['None'] + self.config_manager.get_player_names()
        self.cmb_player['values'] = players
        self.player_var.set('None')

        duration_ms = 0
        if self.config_manager.game:
            hud_gen, _ = self.renderer.get_or_create_generators(
                game=self.config_manager.game,
                player_name=None,
                config=self.config_manager.config,
            )
            max_ms = hud_gen.get_video_end_ms()
        else:
            extra_ms = self.config_manager.config.get(
                'extra_footage_ms', DEFAULT_EXTRA_FOOTAGE_MS
            )
            pregame_ms = self.config_manager.config.get(
                'pregame_delay_ms', DEFAULT_PREGAME_DELAY_MS
            )
            max_ms = duration_ms + extra_ms + pregame_ms

        self.max_time_ms = max(0, int(max_ms))
        self.slider.config(to=float(self.max_time_ms))
        self.slider_var.set(0.0)
        self.current_time_ms = 0
        self._update_time_label(0)
        self.update_preview()

    def on_video_loaded(self) -> None:
        """Updates slider bounds when needed and refreshes preview."""
        has_tdf = bool(self.config_manager.game or self.config_manager.tdf_path)
        if not has_tdf and self.config_manager.video_reader is not None:
            self.max_time_ms = max(
                0, int(self.config_manager.video_reader.duration_ms)
            )
            self.slider.config(to=float(self.max_time_ms))
            self.slider_var.set(0.0)
            self.current_time_ms = 0
            self._update_time_label(0)
        self.update_preview()

    def _on_player_changed(self, event: tk.Event) -> None:
        """Triggers updates when focused player is changed.

        Args:
            event: The combobox select event.
        """
        self.update_preview()
        if self.on_player_changed_callback:
            self.on_player_changed_callback(self.player_var.get())

    def _focus_preview_widget(self, event: tk.Event) -> None:
        """Moves keyboard focus to the render visualization widget.

        Args:
            event: The mouse click event.
        """
        self.lbl_image.focus_set()

    def set_time_ms(
        self,
        time_ms: int,
        immediate: bool = True,
    ) -> None:
        """Sets the current preview timestamp and updates all time widgets.

        Args:
            time_ms: Target timestamp in milliseconds (clamped to valid range).
            immediate: If True, renders immediately; otherwise schedules a
                debounced render.
        """
        clamped_ms = max(0, min(self.max_time_ms, int(time_ms)))
        self.current_time_ms = clamped_ms
        self.config_manager.current_time_ms = clamped_ms
        self.slider_var.set(float(clamped_ms))
        self._update_time_label(clamped_ms)
        if self.on_time_changed_callback:
            self.on_time_changed_callback(clamped_ms)
        if immediate:
            self.update_preview()
        else:
            self.schedule_preview(debounce_ms=100)

    def _on_time_entry_commit(self) -> None:
        """Parses and applies a manually entered millisecond timestamp."""
        raw = self.time_ms_var.get().strip().replace(',', '')
        try:
            parsed_ms = int(float(raw))
        except ValueError:
            self.time_ms_var.set(str(self.current_time_ms))
            return

        clamped_ms = max(0, min(self.max_time_ms, parsed_ms))
        if clamped_ms == self.current_time_ms:
            self.time_ms_var.set(str(clamped_ms))
            return
        self.set_time_ms(time_ms=clamped_ms, immediate=True)

    def step_frame(self, delta: int) -> None:
        """Steps the preview timestamp forward or backward by one video frame.

        Args:
            delta: Frame step direction (+1 for next frame, -1 for previous).
        """
        raw_fps = self.config_manager.config.get('fps', DEFAULT_FPS)
        try:
            fps = float(raw_fps)
        except (TypeError, ValueError):
            fps = float(DEFAULT_FPS)
        if fps <= 0.0:
            fps = float(DEFAULT_FPS)

        current_frame = round(self.current_time_ms * fps / MS_PER_SECOND)
        target_ms = round((current_frame + delta) * MS_PER_SECOND / fps)
        if target_ms == self.current_time_ms and delta != 0:
            target_ms = self.current_time_ms + delta
        clamped_ms = max(0, min(self.max_time_ms, int(target_ms)))
        if clamped_ms == self.current_time_ms:
            return
        self.set_time_ms(time_ms=clamped_ms, immediate=True)

    def _on_slider_move(self, val: str) -> None:
        """Handles slider moves to update label and schedule preview render.

        Args:
            val: The current slider value as string.
        """
        val_ms = int(float(val))
        self.current_time_ms = val_ms
        self.config_manager.current_time_ms = val_ms
        self._update_time_label(val_ms)
        if self.on_time_changed_callback:
            self.on_time_changed_callback(val_ms)
        self.schedule_preview(debounce_ms=100)

    def _update_time_label(self, time_ms: int) -> None:
        """Formats and sets the text for the time indicator and entry.

        Args:
            time_ms: The timestamp in milliseconds.
        """
        total_sec = time_ms // MS_PER_SECOND
        min_part = total_sec // SECONDS_PER_MINUTE
        sec_part = total_sec % SECONDS_PER_MINUTE
        self.time_ms_var.set(str(time_ms))
        self.lbl_time.config(text=f'ms ({min_part:02d}:{sec_part:02d})')

    def schedule_preview(self, debounce_ms: int = 250) -> None:
        """Schedules a debounced preview update after the given delay.

        Args:
            debounce_ms: Delay in milliseconds before triggering render.
        """
        self._cancel_debounce_timer()
        self._debounce_timer_id = str(
            self.after(debounce_ms, self._on_debounce_fired)
        )

    def _cancel_debounce_timer(self) -> None:
        """Cancels any pending debounced preview update timer."""
        if self._debounce_timer_id is not None:
            try:
                self.after_cancel(self._debounce_timer_id)
            except Exception:
                pass
            self._debounce_timer_id = None

    def _on_debounce_fired(self) -> None:
        """Invoked when the debounce timer elapses."""
        self._debounce_timer_id = None
        self.update_preview()

    def update_preview(
        self,
        sync: bool = False,
        debounce_ms: int = 0,
    ) -> None:
        """Renders the current frame either in-memory or via subprocess.

        Args:
            sync: Whether to force synchronous rendering on the caller thread.
            debounce_ms: Optional debounce delay in milliseconds.
        """
        if debounce_ms > 0:
            self.schedule_preview(debounce_ms=debounce_ms)
            return

        self._cancel_debounce_timer()

        if (
            not self.config_manager.tdf_path
            and not self.config_manager.game
            and not self.config_manager.video_path
        ):
            self.lbl_image.config(
                text='Please load a TDF file to enable preview.'
            )
            return

        if self.last_rendered_image is None:
            self.lbl_image.config(text='Rendering frame, please wait...')
            self.update_idletasks()

        self._render_generation += 1
        gen_id = self._render_generation

        p_focus = self.player_var.get()
        norm_player = p_focus if p_focus and p_focus != 'None' else None
        cfg_copy = copy.deepcopy(self.config_manager.config)
        game = self.config_manager.game
        tdf_path = self.config_manager.tdf_path
        time_ms = self.current_time_ms
        base_cmd = self.config_manager.get_lfdata_command()

        if sync or not self.async_render:
            self._execute_render(
                gen_id=gen_id,
                game=game,
                tdf_path=tdf_path,
                time_ms=time_ms,
                config=cfg_copy,
                player_name=norm_player,
                base_cmd=base_cmd,
            )
        else:
            thread = threading.Thread(
                target=self._execute_render,
                kwargs={
                    'gen_id': gen_id,
                    'game': game,
                    'tdf_path': tdf_path,
                    'time_ms': time_ms,
                    'config': cfg_copy,
                    'player_name': norm_player,
                    'base_cmd': base_cmd,
                },
                daemon=True,
            )
            thread.start()

    def _execute_render(
        self,
        gen_id: int,
        game: object | None,
        tdf_path: str | None,
        time_ms: int,
        config: dict[str, object],
        player_name: str | None,
        base_cmd: list[str],
    ) -> None:
        """Executes the render operation and delivers result back to the UI.

        Args:
            gen_id: Render generation sequence integer.
            game: Optional LFGame model instance.
            tdf_path: Optional path to the TDF file.
            time_ms: Timestamp in milliseconds to render.
            config: Video layout configuration dictionary.
            player_name: Optional focused player codename string.
            base_cmd: CLI executable prefix command list.
        """
        if gen_id != self._render_generation:
            return

        try:
            from lfdata.model.objects.game import LFGame

            lf_game = game if isinstance(game, LFGame) else None
            if lf_game is None and tdf_path is None:
                res_w, res_h = resolve_config_resolution(config=config)
                img: Image.Image | None = Image.new(
                    'RGBA', (res_w, res_h), (0, 0, 0, 0)
                )
            else:
                img = self.renderer.render_frame(
                    game=lf_game,
                    tdf_path=tdf_path,
                    time_ms=time_ms,
                    config=config,
                    player_name=player_name,
                    base_cmd=base_cmd,
                    is_cancelled=lambda: gen_id != self._render_generation,
                )
            if img is None or gen_id != self._render_generation:
                return

            bg_img = self.config_manager.get_video_frame_at(time_ms=time_ms)
            if gen_id != self._render_generation:
                return

            if self.async_render:
                self.after(
                    0,
                    lambda: self._on_render_success(
                        img=img, gen_id=gen_id, bg_img=bg_img
                    ),
                )
            else:
                self._on_render_success(img=img, gen_id=gen_id, bg_img=bg_img)
        except Exception as e:
            if gen_id != self._render_generation:
                return
            err_msg = str(e)
            if self.async_render:
                self.after(
                    0,
                    lambda: self._on_render_error(
                        err_msg=err_msg, gen_id=gen_id
                    ),
                )
            else:
                self._on_render_error(err_msg=err_msg, gen_id=gen_id)

    def _on_render_success(
        self,
        img: Image.Image,
        gen_id: int,
        bg_img: Image.Image | None = None,
    ) -> None:
        """Displays the newly rendered frame if the generation is still current.

        Args:
            img: The rendered PIL image.
            gen_id: The render generation sequence ID.
            bg_img: Optional background video frame image.
        """
        if gen_id != self._render_generation:
            return
        self.last_rendered_image = img
        self.last_rendered_bg_image = bg_img
        self._show_image(img, bg_img=bg_img)

    def _on_render_error(self, err_msg: str, gen_id: int) -> None:
        """Displays an error message if the generation is still current.

        Args:
            err_msg: The error message string.
            gen_id: The render generation sequence ID.
        """
        if gen_id != self._render_generation:
            return
        self.lbl_image.config(text=f'Failed to render: {err_msg}')

    def _compose_preview_image(
        self,
        resized_img: Image.Image,
        canvas_w: int,
        canvas_h: int,
        bg_img: Image.Image | None = None,
    ) -> Image.Image:
        """Composites the scaled HUD over background video or black backdrop.

        Ensures at least UI_MIN_MARGIN_PX pixels of dark gray border surround
        the renderable output area in every direction.

        Args:
            resized_img: Scaled preview frame image.
            canvas_w: Width of the preview container in pixels.
            canvas_h: Height of the preview container in pixels.
            bg_img: Optional background video frame image to place behind HUD.

        Returns:
            Composited RGB PIL image sized for the preview container.
        """
        if not isinstance(resized_img, Image.Image):
            return resized_img

        backdrop_w = max(canvas_w, resized_img.width + 2 * UI_MIN_MARGIN_PX)
        backdrop_h = max(canvas_h, resized_img.height + 2 * UI_MIN_MARGIN_PX)
        backdrop = Image.new('RGB', (backdrop_w, backdrop_h), UI_OUTSIDE_BG_RGB)
        if isinstance(bg_img, Image.Image):
            fitted_bg = ImageOps.fit(
                bg_img.convert('RGB'),
                resized_img.size,
                method=Image.Resampling.BILINEAR,
                centering=(0.5, 0.5),
            )
            render_bg = fitted_bg.convert('RGBA')
        else:
            render_bg = Image.new(
                'RGBA', resized_img.size, UI_PREVIEW_RENDER_BG_RGBA
            )
        composited = Image.alpha_composite(
            render_bg, resized_img.convert('RGBA')
        ).convert('RGB')
        offset_x = (backdrop_w - resized_img.width) // 2
        offset_y = (backdrop_h - resized_img.height) // 2
        backdrop.paste(composited, (offset_x, offset_y))
        return backdrop

    def _show_image(
        self,
        raw_img: Image.Image,
        bg_img: Image.Image | None = None,
    ) -> None:
        """Resizes and displays the PIL image on the label.

        Args:
            raw_img: The PIL image object.
            bg_img: Optional background video frame image.
        """
        canvas_w = DEFAULT_PREVIEW_WIDTH
        canvas_h = DEFAULT_PREVIEW_HEIGHT
        if hasattr(self.img_frame, 'winfo_width'):
            w = self.img_frame.winfo_width()
            if w > 1:
                canvas_w = w
        if hasattr(self.img_frame, 'winfo_height'):
            h = self.img_frame.winfo_height()
            if h > 1:
                canvas_h = h

        img_w, img_h = raw_img.size
        _, _, fitted_w, fitted_h = compute_fitted_rect(
            container_width=canvas_w,
            container_height=canvas_h,
            content_width=img_w,
            content_height=img_h,
            margin_px=UI_MIN_MARGIN_PX,
        )
        new_w = max(1, int(fitted_w))
        new_h = max(1, int(fitted_h))

        resized = raw_img.resize((new_w, new_h), Image.Resampling.LANCZOS)
        framed = self._compose_preview_image(
            resized_img=resized,
            canvas_w=canvas_w,
            canvas_h=canvas_h,
            bg_img=bg_img,
        )
        photo = ImageTk.PhotoImage(framed)

        self.lbl_image.config(image=photo, text='')
        self.lbl_image.image = photo

    def _on_frame_configure(self, event: tk.Event) -> None:
        """Handles container resizing to upscale/downscale the preview image.

        Args:
            event: The configuration event.
        """
        if self.last_rendered_image:
            self._show_image(
                self.last_rendered_image,
                bg_img=self.last_rendered_bg_image,
            )
