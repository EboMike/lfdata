"""Main application window for the LF data UI desktop application.

This module integrates the top menu bar, element properties editor, layout
arrangement canvas, preview rendering panel, and file I/O operations into
the `LFDataUIApp` Tkinter window.

Usage example:
    from lfdata.ui.app import LFDataUIApp

    app = LFDataUIApp()
    app.mainloop()
"""

import os
import subprocess
import sys
import threading
import tkinter as tk
from pathlib import Path
from tkinter import filedialog, messagebox, ttk
from lfdata.ui.canvas import LayoutCanvas
from lfdata.ui.config_manager import UIConfigManager
from lfdata.ui.constants import (
    DEFAULT_VIDEO_OFFSET_STR,
    format_time_offset_ms,
    parse_time_offset_ms,
)
from lfdata.ui.preferences import UIPreferences
from lfdata.ui.preview import ImagePreview
from lfdata.ui.properties import PropertiesPanel
from lfdata.video.constants import (
    DEFAULT_FPS,
    DEFAULT_FRAME_HEIGHT,
    DEFAULT_FRAME_WIDTH,
    DEFAULT_PREGAME_DELAY_MS,
)


class LFDataUIApp(tk.Tk):
    """Main desktop GUI window for the LF data video configurator application.

    Attributes:
        preferences_path: Optional Path to load/save user preferences JSON.
        is_dirty: True if unsaved layout configuration changes exist.
        config_manager: UIConfigManager instance managing layout state.
        properties_panel: PropertiesPanel widget for editing element options.
        canvas: LayoutCanvas widget displaying element positions.
        preview: ImagePreview widget rendering live frame previews.
    """

    def __init__(self, preferences_path: Path | None = None) -> None:
        """Initializes the main application window and components.

        Args:
            preferences_path: Custom path to save/load user preferences.
        """
        super().__init__()
        self.preferences_path = preferences_path
        self.is_dirty = False
        self.title('LF Data Video UI Configurator')
        self.geometry('1180x820')
        self.minsize(1024, 768)

        self.config_manager = UIConfigManager()

        self._create_menu()
        self._create_layout()

        # Load initial config to widgets
        self._sync_global_widgets()

        # Set close handler to save geometry
        self.protocol('WM_DELETE_WINDOW', self._on_close)

        # Load preferences on startup
        self._load_preferences_on_startup()

    def _create_menu(self) -> None:
        """Creates the application menu bar."""
        menubar = tk.Menu(self)
        self.config(menu=menubar)

        file_menu = tk.Menu(menubar, tearoff=0)
        menubar.add_cascade(label='File', menu=file_menu)
        file_menu.add_command(
            label='Open Configuration File', command=self._open_config
        )
        file_menu.add_command(
            label='Save Configuration File', command=self._save_config
        )
        file_menu.add_command(
            label='Save Configuration File As...',
            command=self._save_config_as,
        )
        file_menu.add_separator()
        file_menu.add_command(label='Exit', command=self._on_close)

    def _create_layout(self) -> None:
        """Sets up the grid layout divisions for the UI."""
        # Top-level horizontal paned window
        main_pane = ttk.PanedWindow(self, orient='horizontal')
        main_pane.pack(fill='both', expand=True, padx=5, pady=5)

        self._create_left_pane(main_pane)
        self._create_right_pane(main_pane)

        # Status Bar
        self.lbl_status = ttk.Label(
            self, text='Ready.', relief='sunken', anchor='w'
        )
        self.lbl_status.pack(fill='x', side='bottom', padx=5, pady=2)

    def _create_left_pane(self, parent: ttk.PanedWindow) -> None:
        """Creates the left vertical pane containing Canvas and Preview.

        Args:
            parent: The parent horizontal paned window.
        """
        left_vertical_pane = ttk.PanedWindow(
            parent, orient='vertical', width=680
        )
        parent.add(left_vertical_pane, weight=1)

        # Canvas Frame (Left - Top)
        canvas_container = ttk.LabelFrame(
            left_vertical_pane, text=' Screen Layout '
        )
        left_vertical_pane.add(canvas_container, weight=3)

        self.canvas = LayoutCanvas(
            canvas_container,
            self.config_manager,
            on_select_callback=self._on_element_selected,
            on_update_callback=self._on_properties_updated,
        )
        self.canvas.pack(fill='both', expand=True, padx=5, pady=5)

        # Preview Frame (Left - Bottom)
        self.preview = ImagePreview(
            left_vertical_pane,
            self.config_manager,
            on_time_changed_callback=self._on_time_changed,
            on_player_changed_callback=self._on_player_changed,
            async_render=True,
        )
        left_vertical_pane.add(self.preview, weight=2)

    def _create_right_pane(self, parent: ttk.PanedWindow) -> None:
        """Creates the right vertical pane containing Properties and Settings.

        Args:
            parent: The parent horizontal paned window.
        """
        right_vertical_pane = ttk.PanedWindow(
            parent, orient='vertical', width=380
        )
        parent.add(right_vertical_pane, weight=0)

        # Properties Frame (Right - Top)
        self.properties = PropertiesPanel(
            right_vertical_pane,
            self.config_manager,
            on_update_callback=self._on_properties_updated,
        )
        right_vertical_pane.add(self.properties, weight=3)

        # Global Settings Frame (Right - Bottom)
        settings_container = ttk.LabelFrame(
            right_vertical_pane, text=' Global Settings '
        )
        right_vertical_pane.add(settings_container, weight=2)

        canvas = tk.Canvas(
            settings_container, borderwidth=0, highlightthickness=0
        )
        scrollbar = ttk.Scrollbar(
            settings_container, orient='vertical', command=canvas.yview
        )
        inner_frame = ttk.Frame(canvas)

        canvas_window = canvas.create_window(
            (0, 0), window=inner_frame, anchor='nw'
        )
        canvas.configure(yscrollcommand=scrollbar.set)

        scrollbar.pack(side='right', fill='y')
        canvas.pack(side='left', fill='both', expand=True)

        inner_frame.bind(
            '<Configure>',
            lambda e: canvas.configure(scrollregion=canvas.bbox('all')),
        )
        canvas.bind(
            '<Configure>',
            lambda e: canvas.itemconfig(canvas_window, width=e.width),
        )

        canvas.bind(
            '<Enter>',
            lambda e: canvas.bind_all(
                '<MouseWheel>',
                lambda ev: (
                    canvas.yview_scroll(int(-1 * (ev.delta / 120)), 'units')
                    if ev.delta
                    else None
                ),
            ),
        )
        canvas.bind('<Leave>', lambda e: canvas.unbind_all('<MouseWheel>'))

        self._create_global_settings(inner_frame)

    def _create_global_settings(self, parent: tk.Widget) -> None:
        """Sets up buttons, inputs, listboxes, and tags inside global settings.

        Args:
            parent: The global settings parent container.
        """
        parent.grid_columnconfigure(1, weight=1)

        # Load TDF Button
        ttk.Label(parent, text='TDF Replay:').grid(
            row=0, column=0, sticky='w', padx=5, pady=5
        )
        self.btn_load_tdf = ttk.Button(
            parent, text='Load TDF File...', command=self._load_tdf
        )
        self.btn_load_tdf.grid(row=0, column=1, sticky='ew', padx=5, pady=5)

        # Load Background Video (MP4) Buttons
        ttk.Label(parent, text='Background MP4:').grid(
            row=1, column=0, sticky='w', padx=5, pady=5
        )
        video_btn_frame = ttk.Frame(parent)
        video_btn_frame.grid(row=1, column=1, sticky='ew', padx=5, pady=5)
        video_btn_frame.columnconfigure(0, weight=1)
        self.btn_load_video = ttk.Button(
            video_btn_frame,
            text='Load MP4 File...',
            command=self._load_video,
        )
        self.btn_load_video.grid(row=0, column=0, sticky='ew')
        self.btn_clear_video = ttk.Button(
            video_btn_frame,
            text='Clear',
            command=self._clear_video,
        )
        self.btn_clear_video.grid(row=0, column=1, padx=(5, 0))

        # Background Video Offset (MM:SS.mmm)
        ttk.Label(parent, text='Video Offset:').grid(
            row=2, column=0, sticky='w', padx=5, pady=5
        )
        self.video_offset_var = tk.StringVar(value=DEFAULT_VIDEO_OFFSET_STR)
        self.ent_video_offset = ttk.Entry(
            parent, textvariable=self.video_offset_var
        )
        self.ent_video_offset.grid(row=2, column=1, sticky='ew', padx=5, pady=5)
        self.ent_video_offset.bind(
            '<FocusOut>', lambda e: self._on_video_offset_changed()
        )
        self.ent_video_offset.bind(
            '<Return>', lambda e: self._on_video_offset_changed()
        )

        # FPS Input
        ttk.Label(parent, text='Video FPS:').grid(
            row=3, column=0, sticky='w', padx=5, pady=5
        )
        self.fps_var = tk.StringVar()
        self.ent_fps = ttk.Entry(parent, textvariable=self.fps_var)
        self.ent_fps.grid(row=3, column=1, sticky='ew', padx=5, pady=5)
        self.ent_fps.bind(
            '<FocusOut>', lambda e: self._on_global_setting_changed()
        )
        self.ent_fps.bind(
            '<Return>', lambda e: self._on_global_setting_changed()
        )

        # Video Size Inputs
        ttk.Label(parent, text='Video Width:').grid(
            row=4, column=0, sticky='w', padx=5, pady=5
        )
        self.width_var = tk.StringVar()
        self.ent_width = ttk.Entry(parent, textvariable=self.width_var)
        self.ent_width.grid(row=4, column=1, sticky='ew', padx=5, pady=5)
        self.ent_width.bind(
            '<FocusOut>', lambda e: self._on_global_setting_changed()
        )
        self.ent_width.bind(
            '<Return>', lambda e: self._on_global_setting_changed()
        )

        ttk.Label(parent, text='Video Height:').grid(
            row=5, column=0, sticky='w', padx=5, pady=5
        )
        self.height_var = tk.StringVar()
        self.ent_height = ttk.Entry(parent, textvariable=self.height_var)
        self.ent_height.grid(row=5, column=1, sticky='ew', padx=5, pady=5)
        self.ent_height.bind(
            '<FocusOut>', lambda e: self._on_global_setting_changed()
        )
        self.ent_height.bind(
            '<Return>', lambda e: self._on_global_setting_changed()
        )

        # Pregame Delay Input
        ttk.Label(parent, text='Pregame Delay (ms):').grid(
            row=6, column=0, sticky='w', padx=5, pady=5
        )
        self.pregame_delay_ms_var = tk.StringVar()
        self.ent_pregame_delay = ttk.Entry(
            parent, textvariable=self.pregame_delay_ms_var
        )
        self.ent_pregame_delay.grid(
            row=6, column=1, sticky='ew', padx=5, pady=5
        )
        self.ent_pregame_delay.bind(
            '<FocusOut>', lambda e: self._on_global_setting_changed()
        )
        self.ent_pregame_delay.bind(
            '<Return>', lambda e: self._on_global_setting_changed()
        )

        # Elements Treeview
        ttk.Label(parent, text='UI Elements:').grid(
            row=7, column=0, sticky='nw', padx=5, pady=5
        )
        list_frame = ttk.Frame(parent)
        list_frame.grid(row=7, column=1, sticky='nsew', padx=5, pady=5)
        parent.rowconfigure(7, weight=1)

        self.lst_elements = ttk.Treeview(
            list_frame,
            show='tree',
            selectmode='browse',
        )
        self.lst_elements.pack(side='left', fill='both', expand=True)
        self.lst_elements.bind('<<TreeviewSelect>>', self._on_tree_select)

        scrollbar = ttk.Scrollbar(
            list_frame, orient='vertical', command=self.lst_elements.yview
        )
        scrollbar.pack(side='right', fill='y')
        self.lst_elements.config(yscrollcommand=scrollbar.set)

        # Generate Video Button
        self.btn_gen_video = ttk.Button(
            parent, text='Generate Video...', command=self._generate_video
        )
        self.btn_gen_video.grid(
            row=8, column=0, columnspan=2, sticky='ew', padx=5, pady=10
        )

    def _sync_global_widgets(self) -> None:
        """Populates the global fields and tree from the config manager."""
        cfg = self.config_manager.config
        self.fps_var.set(str(cfg.get('fps', DEFAULT_FPS)))

        res = cfg.get('resolution', [DEFAULT_FRAME_WIDTH, DEFAULT_FRAME_HEIGHT])
        self.width_var.set(str(res[0]))
        self.height_var.set(str(res[1]))

        self.pregame_delay_ms_var.set(
            str(cfg.get('pregame_delay_ms', DEFAULT_PREGAME_DELAY_MS))
        )

        # Populate elements tree
        self.lst_elements.delete(*self.lst_elements.get_children())
        elements = cfg.get('elements', {})
        for name in sorted(elements.keys()):
            self.lst_elements.insert('', 'end', iid=name, text=name)

    def _on_element_selected(self, name: str | None) -> None:
        """Handles selection sync when element is chosen via canvas or tree.

        Args:
            name: The selected element name.
        """
        self.properties.load_element(name)

        # Synchronize tree selection
        self.lst_elements.selection_set(())
        if name and self.lst_elements.exists(name):
            self.lst_elements.selection_set(name)
            self.lst_elements.see(name)

    def _on_tree_select(self, event: tk.Event) -> None:
        """Handles tree item clicks to select element in canvas & forms.

        Args:
            event: The tree selection event.
        """
        selection = self.lst_elements.selection()
        if not selection:
            self.canvas.select_element(None)
            self.properties.load_element(None)
            return
        name = selection[0]
        self.canvas.select_element(name)
        self.properties.load_element(name)

    def _on_properties_updated(self) -> None:
        """Updates layout preview and properties panel when values change."""
        self.canvas.refresh_elements()
        self.properties.load_element(self.canvas.selected_element)
        self.preview.update_preview(debounce_ms=150)
        self._set_dirty(True)

    def _on_time_changed(self, time_ms: int) -> None:
        """Handles slider time changes to update canvas and properties panel.

        Args:
            time_ms: The current preview time in milliseconds.
        """
        self.canvas.refresh_elements()
        self.properties.load_element(self.canvas.selected_element)

    def _on_global_setting_changed(self) -> None:
        """Applies FPS and Resolution edits back to config."""
        dirty = False
        try:
            fps = int(self.fps_var.get())
            if self.config_manager.config.get('fps') != fps:
                self.config_manager.update_global_setting('fps', fps)
                dirty = True
        except ValueError:
            pass

        res_changed = False
        try:
            w = int(self.width_var.get())
            h = int(self.height_var.get())
            if (
                w > 0
                and h > 0
                and self.config_manager.config.get('resolution') != [w, h]
            ):
                self.config_manager.update_global_setting('resolution', [w, h])
                res_changed = True
                dirty = True
        except ValueError:
            pass

        try:
            delay = int(self.pregame_delay_ms_var.get())
            curr = self.config_manager.config.get('pregame_delay_ms')
            if curr != delay:
                self.config_manager.update_global_setting(
                    'pregame_delay_ms', delay
                )
                dirty = True
        except ValueError:
            pass

        if res_changed:
            self.canvas.refresh_elements()
            self.preview.update_preview(debounce_ms=150)

        if dirty:
            self._set_dirty(True)

    def _load_tdf_path(self, path: str) -> None:
        """Loads a TDF file path and updates the UI.

        Args:
            path: Path to the TDF file.
        """
        self.config_manager.load_tdf(path)
        self.preview.on_tdf_loaded()
        self.lbl_status.config(text=f'TDF Loaded: {os.path.basename(path)}')
        self._save_preferences(tdf_path=path)

    def _load_tdf(self) -> None:
        """Prompts user to select a TDF file and parses it."""
        path = filedialog.askopenfilename(
            title='Open TDF Replay File',
            filetypes=[('TDF Files', '*.tdf'), ('All Files', '*.*')],
        )
        if not path:
            return

        status_text = f'Loading TDF: {os.path.basename(path)}...'
        self.lbl_status.config(text=status_text)
        self.update_idletasks()

        try:
            self._load_tdf_path(path)
        except Exception as e:
            messagebox.showerror('Error Loading TDF', str(e))
            self.lbl_status.config(text='Failed to load TDF.')

    def _load_video_path(self, path: str) -> None:
        """Loads a background MP4 video file and refreshes the preview.

        Args:
            path: Path to the background video file.
        """
        self.config_manager.load_video(path)
        self.preview.on_video_loaded()
        self.lbl_status.config(text=f'Video Loaded: {os.path.basename(path)}')
        self._save_preferences(video_path=path)

    def _load_video(self) -> None:
        """Prompts user to select an MP4 video file for background preview."""
        path = filedialog.askopenfilename(
            title='Open Background Video File',
            filetypes=[
                ('MP4 Files', '*.mp4'),
                ('Video Files', '*.mp4 *.mov *.mkv *.avi'),
                ('All Files', '*.*'),
            ],
        )
        if not path:
            return

        try:
            self._load_video_path(path)
        except Exception as e:
            messagebox.showerror('Error Loading Video', str(e))
            self.lbl_status.config(text='Failed to load video.')

    def _clear_video(self) -> None:
        """Unloads the background MP4 video and refreshes the preview."""
        self.config_manager.clear_video()
        self.preview.last_rendered_bg_image = None
        self.preview.update_preview()
        self.lbl_status.config(text='Background video cleared.')
        self._save_preferences(video_path='')

    def _on_video_offset_changed(self) -> None:
        """Validates and applies the MM:SS.mmm background video offset."""
        raw = self.video_offset_var.get()
        try:
            offset_ms = parse_time_offset_ms(raw_offset=raw)
        except ValueError:
            self.video_offset_var.set(
                format_time_offset_ms(
                    offset_ms=self.config_manager.video_offset_ms
                )
            )
            self.lbl_status.config(
                text='Invalid video offset (expected MM:SS.mmm).'
            )
            return

        formatted = format_time_offset_ms(offset_ms=offset_ms)
        self.video_offset_var.set(formatted)
        if self.config_manager.video_offset_ms != offset_ms:
            self.config_manager.video_offset_ms = offset_ms
            self._save_preferences(video_offset_ms=offset_ms)
            if self.config_manager.video_reader is not None:
                self.preview.update_preview(debounce_ms=100)

    def _load_config_path(self, path: str) -> None:
        """Loads a configuration path and updates the UI.

        Args:
            path: Path to the configuration file.
        """
        self.config_manager.load_config(path)
        self._sync_global_widgets()
        self.canvas.select_element(None)
        self.canvas.refresh_elements()
        self.preview.update_preview()
        self.lbl_status.config(text=f'Loaded config: {os.path.basename(path)}')
        self._save_preferences(config_path=path)
        self._set_dirty(False)

    def _open_config(self) -> None:
        """Prompts user to load a YAML config file and updates UI elements."""
        path = filedialog.askopenfilename(
            title='Open Configuration File',
            filetypes=[('YAML Files', '*.yaml'), ('All Files', '*.*')],
        )
        if not path:
            return

        try:
            self._load_config_path(path)
        except Exception as e:
            messagebox.showerror('Error Loading Config', str(e))

    def _save_config(self) -> bool:
        """Saves current configuration, overwriting if path exists.

        Returns:
            bool: True if saved successfully, False if cancelled or failed.
        """
        path = self.config_manager.config_path
        if path:
            try:
                self.config_manager.save_config(path)
                self.lbl_status.config(
                    text=f'Saved config: {os.path.basename(path)}'
                )
                self._save_preferences(config_path=path)
                self._set_dirty(False)
                return True
            except Exception as e:
                messagebox.showerror('Error Saving Config', str(e))
                return False
        else:
            return self._save_config_as()

    def _save_config_as(self) -> bool:
        """Prompts user for filename and saves current configuration.

        Returns:
            bool: True if saved successfully, False if cancelled or failed.
        """
        curr_path = self.config_manager.config_path
        initial_dir = os.path.dirname(curr_path) if curr_path else None
        initial_file = os.path.basename(curr_path) if curr_path else None

        path = filedialog.asksaveasfilename(
            title='Save Configuration File As',
            defaultextension='.yaml',
            filetypes=[('YAML Files', '*.yaml'), ('All Files', '*.*')],
            initialdir=initial_dir,
            initialfile=initial_file,
        )
        if not path:
            return False

        try:
            self.config_manager.save_config(path)
            self.config_manager.config_path = path
            self.lbl_status.config(
                text=f'Saved config: {os.path.basename(path)}'
            )
            self._save_preferences(config_path=path)
            self._set_dirty(False)
            return True
        except Exception as e:
            messagebox.showerror('Error Saving Config', str(e))
            return False

    def _get_preferences_path(self) -> Path:
        """Gets the path to the user preferences file.

        Returns:
            Path: The path to the preferences file.
        """
        if self.preferences_path is not None:
            return self.preferences_path
        if 'pytest' in sys.modules or 'unittest' in sys.modules:
            return Path('dummy_nonexistent_pref.json')
        return Path.home() / '.lfdata_preferences.json'

    def _on_player_changed(self, player_name: str) -> None:
        """Persists the selected focus player in user preferences.

        Args:
            player_name: Newly selected player name or 'None'.
        """
        self._save_preferences(focus_player=player_name)

    def _save_preferences(
        self,
        tdf_path: str | None = None,
        config_path: str | None = None,
        video_path: str | None = None,
        video_offset_ms: int | None = None,
        focus_player: str | None = None,
    ) -> None:
        """Saves user preferences to the preferences file.

        Args:
            tdf_path: Optional path to the TDF file to remember.
            config_path: Optional path to the configuration file to remember.
            video_path: Optional path to the background video file ('' clears).
            video_offset_ms: Optional background video offset in milliseconds.
            focus_player: Optional focus player name to remember ('' or 'None'
                clears).
        """
        pref_path = self._get_preferences_path()
        prefs = UIPreferences.load(pref_path)

        if tdf_path is not None:
            prefs.most_recent_tdf = tdf_path
        if config_path is not None:
            prefs.most_recent_config = config_path
        if video_path is not None:
            prefs.most_recent_video = video_path or None
        if video_offset_ms is not None:
            prefs.video_offset_ms = max(0, video_offset_ms)
        if focus_player is not None:
            prefs.most_recent_focus_player = (
                focus_player
                if focus_player and focus_player != 'None'
                else None
            )

        try:
            geom = self.geometry()
            if isinstance(geom, str):
                prefs.window_geometry = geom
        except Exception:
            pass

        prefs.save(pref_path)

    def _load_preferences_on_startup(self) -> None:
        """Loads and processes saved user preferences on startup."""
        pref_path = self._get_preferences_path()
        if not pref_path.exists():
            return

        prefs = UIPreferences.load(pref_path)

        if prefs.window_geometry:
            try:
                self.geometry(prefs.window_geometry)
            except Exception:
                pass

        self.config_manager.video_offset_ms = max(0, prefs.video_offset_ms)
        self.video_offset_var.set(
            format_time_offset_ms(offset_ms=self.config_manager.video_offset_ms)
        )

        config_path = prefs.most_recent_config
        if config_path and os.path.exists(config_path):
            try:
                self._load_config_path(config_path)
            except Exception:
                pass

        tdf_path = prefs.most_recent_tdf
        if tdf_path and os.path.exists(tdf_path):
            try:
                self._load_tdf_path(tdf_path)
            except Exception:
                pass

        video_path = prefs.most_recent_video
        if video_path and os.path.exists(video_path):
            try:
                self._load_video_path(video_path)
            except Exception:
                pass

        focus_player = prefs.most_recent_focus_player
        if focus_player:
            try:
                available = self.preview.cmb_player['values']
                if focus_player in available:
                    self.preview.player_var.set(focus_player)
                    self.preview.update_preview()
            except Exception:
                pass

    def _on_close(self) -> None:
        """Saves preferences and exits the application when closed."""
        if self.config_manager.config_path and self.is_dirty:
            res = messagebox.askyesnocancel(
                'Unsaved Changes',
                'You have unsaved changes to your configuration file. '
                'Do you want to save them before exiting?',
            )
            if res is True:
                if not self._save_config():
                    return
            elif res is None:
                return

        try:
            self._save_preferences()
        except Exception:
            pass
        self.config_manager.clear_video()
        self.destroy()

    def _set_dirty(self, value: bool) -> None:
        """Sets the dirty (unsaved changes) state and updates title/status.

        Args:
            value: The new dirty state value.
        """
        self.is_dirty = value
        title_base = 'LF Data Video UI Configurator'
        path = self.config_manager.config_path
        if path:
            title_base = f'{title_base} - {os.path.basename(path)}'
        if value:
            self.title(f'{title_base} *')
        else:
            self.title(title_base)

    def _generate_video(self) -> None:
        """Triggers video generation with path selection and worker thread."""
        if not self.config_manager.tdf_path:
            messagebox.showwarning(
                'Missing TDF', 'Please load a TDF replay file first.'
            )
            return

        out_path = filedialog.asksaveasfilename(
            title='Save Generated Video',
            filetypes=[
                ('WebM Video', '*.webm'),
                ('QuickTime Movie', '*.mov'),
                ('MP4 Video', '*.mp4'),
                ('All Files', '*.*'),
            ],
        )
        if not out_path:
            return

        # Save config to a temporary file for rendering
        import tempfile

        temp_cfg = os.path.join(tempfile.gettempdir(), 'video_gen_config.yaml')
        self.config_manager.save_config(temp_cfg)

        player_focus = self.preview.player_var.get()
        player_focus_param = (
            player_focus if player_focus and player_focus != 'None' else None
        )

        # Disable compile button and start thread
        self.btn_gen_video['state'] = tk.DISABLED
        self.lbl_status.config(text='Generating video, please wait...')

        threading.Thread(
            target=self._run_video_compilation,
            args=(out_path, temp_cfg, player_focus_param),
            daemon=True,
        ).start()

    def _run_video_compilation(
        self, output_path: str, temp_cfg_path: str, player_focus: str | None
    ) -> None:
        """Background thread worker to compile the video via lfdata subprocess.

        Args:
            output_path: The target video output path.
            temp_cfg_path: The temporary config YAML file path.
            player_focus: The player focus name.
        """
        cmd = self.config_manager.get_lfdata_command() + [
            '--input_tdf',
            self.config_manager.tdf_path,
            '--config',
            temp_cfg_path,
            '--video_out',
            output_path,
        ]
        if player_focus:
            cmd.extend(['--video_player', player_focus])

        try:
            subprocess.run(cmd, capture_output=True, text=True, check=True)
            # Safe callback to main GUI thread
            self.after(
                0,
                self._on_compilation_done,
                True,
                f'Video generated successfully at: {output_path}',
            )
        except subprocess.CalledProcessError as e:
            err_msg = e.stderr or e.stdout or str(e)
            self.after(
                0,
                self._on_compilation_done,
                False,
                f'Compilation failed:\n{err_msg}',
            )
        except Exception as e:
            self.after(
                0, self._on_compilation_done, False, f'Unexpected error: {e}'
            )

    def _on_compilation_done(self, success: bool, msg: str) -> None:
        """Called on the main thread when compilation finishes.

        Args:
            success: Whether compilation was successful.
            msg: The completion or error message.
        """
        self.btn_gen_video['state'] = tk.NORMAL
        if success:
            self.lbl_status.config(text='Video generation completed.')
            messagebox.showinfo('Success', msg)
        else:
            self.lbl_status.config(text='Video generation failed.')
            messagebox.showerror('Generation Error', msg)
