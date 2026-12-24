import os
from pathlib import Path
from unittest.mock import MagicMock, patch
from typing import Any
import pytest


@pytest.fixture(autouse=True)
def cleanup_dummy_pref():
    """Fixture to clean up dummy preferences files after each test."""
    yield
    dummy = Path('dummy_nonexistent_pref.json')
    if dummy.exists():
        try:
            os.remove(dummy)
        except Exception:
            pass


class DummyStringVar:
    """Mock StringVar for testing."""

    def __init__(self, value: str = '') -> None:
        self._val = str(value)

    def get(self) -> str:
        return self._val

    def set(self, value: str) -> None:
        self._val = str(value)


class DummyDoubleVar:
    """Mock DoubleVar for testing."""

    def __init__(self, value: float = 0.0) -> None:
        self._val = float(value)

    def get(self) -> float:
        return self._val

    def set(self, value: float) -> None:
        self._val = float(value)


class DummyBooleanVar:
    """Mock BooleanVar for testing."""

    def __init__(self, value: bool = False) -> None:
        self._val = bool(value)

    def get(self) -> bool:
        return self._val

    def set(self, value: bool) -> None:
        self._val = bool(value)


class DummyWidget:
    """Mock Tkinter widget to prevent display dependencies."""

    def __init__(self, *args: Any, **kwargs: Any) -> None:
        self._state: str = 'normal'
        self.image: Any = None
        self.text: str = ''
        self._items: list[str] = []
        self._selection: list[Any] = []
        self._mapped: bool = True
        self._options: dict[str, Any] = {}

    def grid(self, *args: Any, **kwargs: Any) -> None:
        self._mapped = True

    def pack(self, *args: Any, **kwargs: Any) -> None:
        self._mapped = True

    def place(self, *args: Any, **kwargs: Any) -> None:
        self._mapped = True

    def pack_propagate(self, *args: Any, **kwargs: Any) -> None:
        pass

    def grid_propagate(self, *args: Any, **kwargs: Any) -> None:
        pass

    def grid_remove(self, *args: Any, **kwargs: Any) -> None:
        self._mapped = False

    def bind(self, *args: Any, **kwargs: Any) -> None:
        pass

    def grid_columnconfigure(self, *args: Any, **kwargs: Any) -> None:
        pass

    def grid_rowconfigure(self, *args: Any, **kwargs: Any) -> None:
        pass

    def rowconfigure(self, *args: Any, **kwargs: Any) -> None:
        pass

    def columnconfigure(self, *args: Any, **kwargs: Any) -> None:
        pass

    def winfo_children(self) -> list[Any]:
        return []

    def winfo_ismapped(self) -> bool:
        return self._mapped

    def winfo_width(self) -> int:
        return 300

    def winfo_height(self) -> int:
        return 150

    def __setitem__(self, key: str, value: Any) -> None:
        self._options[key] = value
        if key == 'state':
            self._state = value
        elif key == 'text':
            self.text = str(value)
        elif key == 'image':
            self.image = value

    def __getitem__(self, key: str) -> Any:
        return self._options.get(key)

    def config(self, *args: Any, **kwargs: Any) -> None:
        self._options.update(kwargs)
        if 'image' in kwargs:
            self.image = kwargs['image']
        if 'text' in kwargs:
            self.text = kwargs['text']

    def configure(self, *args: Any, **kwargs: Any) -> None:
        self.config(*args, **kwargs)

    def update_idletasks(self) -> None:
        pass

    def update(self) -> None:
        pass

    def after(self, *args: Any, **kwargs: Any) -> None:
        pass

    def title(self, *args: Any, **kwargs: Any) -> None:
        pass

    def geometry(self, *args: Any, **kwargs: Any) -> None:
        pass

    def minsize(self, *args: Any, **kwargs: Any) -> None:
        pass

    def protocol(self, *args: Any, **kwargs: Any) -> None:
        pass

    def destroy(self) -> None:
        pass

    def add(self, *args: Any, **kwargs: Any) -> None:
        pass

    def set(self, *args: Any, **kwargs: Any) -> None:
        pass

    def get(self, *args: Any, **kwargs: Any) -> Any:
        if args and isinstance(args[0], int):
            idx = args[0]
            if 0 <= idx < len(self._items):
                return self._items[idx]
        return ''

    # Listbox / Treeview common methods
    def delete(self, *args: Any, **kwargs: Any) -> None:
        self._items = []

    def insert(self, *args: Any, **kwargs: Any) -> str:
        if len(args) >= 2 and isinstance(args[0], str):
            iid = kwargs.get('iid', args[2] if len(args) > 2 else None)
            text = kwargs.get('text', args[3] if len(args) > 3 else '')
            item_name = iid or text
            if item_name:
                self._items.append(str(item_name))
                return str(item_name)
        elif len(args) >= 2:
            self._items.append(str(args[1]))
            return str(args[1])
        return ''

    def curselection(self) -> list[int]:
        res = []
        for s in self._selection:
            if s in self._items:
                res.append(self._items.index(s))
        return res

    def selection_clear(self, *args: Any) -> None:
        self._selection = []

    def selection_set(self, *args: Any) -> None:
        if not args:
            self._selection = []
            return
        val = args[0]
        if isinstance(val, (list, tuple)):
            self._selection = list(val)
        else:
            self._selection = [val]

    def selection(self) -> list[Any]:
        return self._selection

    def get_children(self) -> list[str]:
        return self._items

    def exists(self, item: str) -> bool:
        return item in self._items

    def item(self, item: str, **kwargs: Any) -> None:
        pass

    def identify_row(self, y: int) -> str | None:
        return self._items[0] if self._items else None

    def identify_element(self, x: int, y: int) -> str:
        return 'image'

    def see(self, index: Any) -> None:
        pass

    def yview(self, *args: Any, **kwargs: Any) -> None:
        pass


class DummyCanvas(DummyWidget):
    """Mock Canvas widget for testing."""

    def __init__(self, *args: Any, **kwargs: Any) -> None:
        super().__init__(*args, **kwargs)
        self.selected_element = None

    def delete(self, *args: Any, **kwargs: Any) -> None:
        pass

    def create_line(self, *args: Any, **kwargs: Any) -> int:
        return 1

    def create_rectangle(self, *args: Any, **kwargs: Any) -> int:
        return 1

    def create_oval(self, *args: Any, **kwargs: Any) -> int:
        return 1

    def create_text(self, *args: Any, **kwargs: Any) -> int:
        return 1

    def create_window(self, *args: Any, **kwargs: Any) -> int:
        return 1

    def itemconfig(self, *args: Any, **kwargs: Any) -> None:
        pass

    def yview_scroll(self, *args: Any, **kwargs: Any) -> None:
        pass

    def bbox(self, *args: Any, **kwargs: Any) -> tuple[int, int, int, int]:
        return (0, 0, 100, 100)

    def select_element(self, *args: Any, **kwargs: Any) -> None:
        pass

    def refresh_elements(self, *args: Any, **kwargs: Any) -> None:
        pass


class DummyMenu:
    """Mock Menu widget for testing."""

    def __init__(self, *args: Any, **kwargs: Any) -> None:
        pass

    def add_cascade(self, *args: Any, **kwargs: Any) -> None:
        pass

    def add_command(self, *args: Any, **kwargs: Any) -> None:
        pass

    def add_separator(self, *args: Any, **kwargs: Any) -> None:
        pass


# Patch all Tkinter classes globally
import tkinter  # noqa: E402
import tkinter.ttk  # noqa: E402

tkinter.Tk = DummyWidget
tkinter.Canvas = DummyCanvas
tkinter.Menu = DummyMenu
tkinter.Listbox = DummyWidget
tkinter.StringVar = DummyStringVar
tkinter.DoubleVar = DummyDoubleVar
tkinter.BooleanVar = DummyBooleanVar

tkinter.ttk.PanedWindow = DummyWidget
tkinter.ttk.Frame = DummyWidget
tkinter.ttk.LabelFrame = DummyWidget
tkinter.ttk.Label = DummyWidget
tkinter.ttk.Entry = DummyWidget
tkinter.ttk.Combobox = DummyWidget
tkinter.ttk.Scale = DummyWidget
tkinter.ttk.Button = DummyWidget
tkinter.ttk.Scrollbar = DummyWidget
tkinter.ttk.Checkbutton = DummyWidget
tkinter.ttk.Treeview = DummyWidget
tkinter.NORMAL = 'normal'
tkinter.DISABLED = 'disabled'

from lfdata.ui.app import LFDataUIApp  # noqa: E402


def test_app_initialization() -> None:
    """Tests initializing the main application and populating settings."""
    app = LFDataUIApp()

    # Check that managers and sub-panels were instantiated
    assert app.config_manager is not None
    assert app.canvas is not None
    assert app.properties is not None
    assert app.preview is not None

    # Check global settings fields initial values (from DEFAULT_CONFIG)
    assert app.fps_var.get() == '60'
    assert app.width_var.get() == '1920'
    assert app.height_var.get() == '1080'
    assert app.pregame_delay_ms_var.get() == '0'
    assert app.video_offset_var.get() == '00:00.000'

    # Check that Listbox contains some elements
    assert app.lst_elements._items
    assert 'time' in app.lst_elements._items


def test_app_sync_selection() -> None:
    """Tests synchronizing element selection between components."""
    app = LFDataUIApp()

    # Trigger select element
    app._on_element_selected('time')

    # Selected item in listbox should be 'time'
    selected_indices = app.lst_elements.curselection()
    assert selected_indices
    assert app.lst_elements.get(selected_indices[0]) == 'time'
    assert app.properties.selected_element == 'time'


def test_app_global_settings_change() -> None:
    """Tests modifying FPS and Resolution fields updates the config."""
    app = LFDataUIApp()

    # Set new global fields
    app.fps_var.set('30')
    app.width_var.set('1280')
    app.height_var.set('720')
    app.pregame_delay_ms_var.set('2000')

    # Trigger setting changed callback
    app._on_global_setting_changed()

    cfg = app.config_manager.config
    assert cfg.get('fps') == 30
    assert cfg.get('resolution') == [1280, 720]
    assert cfg.get('pregame_delay_ms') == 2000


def test_app_resolution_change_refreshes_canvas_and_preview() -> None:
    """Tests changing resolution refreshes canvas and debounced preview."""
    app = LFDataUIApp()
    app.canvas.refresh_elements = MagicMock()
    app.preview.update_preview = MagicMock()

    app.width_var.set('1080')
    app.height_var.set('1920')
    app._on_global_setting_changed()

    app.canvas.refresh_elements.assert_called_once()
    app.preview.update_preview.assert_called_once_with(debounce_ms=150)


def test_app_video_offset_and_clear_video(tmp_path: Path) -> None:
    """Tests setting MM:SS.mmm video offset, loading, and clearing video."""
    pref_file = tmp_path / 'pref_video.json'
    app = LFDataUIApp(preferences_path=pref_file)
    app.preview = MagicMock()
    app.config_manager.video_reader = MagicMock()

    app.video_offset_var.set('1:23.45')
    app._on_video_offset_changed()
    assert app.config_manager.video_offset_ms == 83450
    assert app.video_offset_var.get() == '01:23.450'
    app.preview.update_preview.assert_called_with(debounce_ms=100)

    # Invalid input reverts to last valid offset
    app.video_offset_var.set('not-a-time')
    app._on_video_offset_changed()
    assert app.config_manager.video_offset_ms == 83450
    assert app.video_offset_var.get() == '01:23.450'

    # Clearing video unloads reader and clears saved video preference
    app.config_manager.video_path = 'clip.mp4'
    app._clear_video()
    assert app.config_manager.video_path is None
    assert app.config_manager.video_reader is None
    app.preview.update_preview.assert_called()


@patch('tkinter.filedialog.askopenfilename')
def test_app_open_config(mock_dialog: MagicMock) -> None:
    """Tests opening a config file updates the settings widgets."""
    app = LFDataUIApp()

    # Create dummy config file content
    import tempfile
    import yaml

    with tempfile.NamedTemporaryFile(
        suffix='.yaml', mode='w', encoding='utf-8', delete=False
    ) as f:
        temp_name = f.name
        yaml.safe_dump(
            {'fps': 24, 'resolution': [640, 480], 'pregame_delay_ms': 500}, f
        )

    try:
        mock_dialog.return_value = temp_name
        app._open_config()

        # Check values were updated
        assert app.fps_var.get() == '24'
        assert app.width_var.get() == '640'
        assert app.height_var.get() == '480'
        assert app.pregame_delay_ms_var.get() == '500'
    finally:
        import os

        if os.path.exists(temp_name):
            os.remove(temp_name)


def test_app_properties_updated_refresh_preview() -> None:
    """Tests that modifying properties triggers an image preview update."""
    app = LFDataUIApp()
    app.preview = MagicMock()

    app._on_properties_updated()

    assert app.preview.update_preview.called


def test_app_save_preferences(tmp_path) -> None:
    """Tests saving user preferences to a JSON file."""
    pref_file = tmp_path / 'pref.json'
    app = LFDataUIApp(preferences_path=pref_file)

    # Set mock geometry return value
    app.geometry = MagicMock(return_value='1180x820+100+100')

    app._save_preferences(
        tdf_path='dummy.tdf',
        config_path='dummy.yaml',
        video_path='dummy.mp4',
        focus_player='AlphaPlayer',
    )

    assert pref_file.exists()
    import json

    with open(pref_file, 'r', encoding='utf-8') as f:
        data = json.load(f)
    assert data.get('most_recent_tdf') == 'dummy.tdf'
    assert data.get('most_recent_config') == 'dummy.yaml'
    assert data.get('most_recent_video') == 'dummy.mp4'
    assert data.get('most_recent_focus_player') == 'AlphaPlayer'
    assert data.get('window_geometry') == '1180x820+100+100'

    # Selecting 'None' clears the saved focus player
    app._on_player_changed('None')
    with open(pref_file, 'r', encoding='utf-8') as f:
        data = json.load(f)
    assert 'most_recent_focus_player' not in data


@patch.object(LFDataUIApp, '_load_video_path')
@patch.object(LFDataUIApp, '_load_config_path')
def test_app_load_preferences_on_startup(
    mock_load_config: MagicMock,
    mock_load_video: MagicMock,
    tmp_path,
) -> None:
    """Tests reloading TDF, MP4, config, and focus player on app startup."""
    pref_file = tmp_path / 'pref.json'
    dummy_tdf = tmp_path / 'dummy.tdf'
    dummy_config = tmp_path / 'dummy.yaml'
    dummy_video = tmp_path / 'dummy.mp4'

    # Write dummy files to disk so os.path.exists passes
    dummy_tdf.write_text('dummy content', encoding='utf-8')
    dummy_config.write_text('dummy content', encoding='utf-8')
    dummy_video.write_bytes(b'dummy video')

    # Save preferences to preferences file
    import json

    pref_data = {
        'most_recent_tdf': str(dummy_tdf),
        'most_recent_config': str(dummy_config),
        'most_recent_video': str(dummy_video),
        'most_recent_focus_player': 'AlphaPlayer',
        'window_geometry': '1180x820+100+100',
    }
    with open(pref_file, 'w', encoding='utf-8') as f:
        json.dump(pref_data, f)

    def load_tdf_with_players(self_app, path: str) -> None:
        self_app.preview.cmb_player['values'] = [
            'None',
            'AlphaPlayer',
            'BetaPlayer',
        ]
        self_app.preview.player_var.set('None')

    with (
        patch.object(LFDataUIApp, 'geometry') as mock_geom,
        patch.object(
            LFDataUIApp,
            '_load_tdf_path',
            autospec=True,
            side_effect=load_tdf_with_players,
        ) as mock_tdf_self,
    ):
        app = LFDataUIApp(preferences_path=pref_file)
        mock_geom.assert_any_call('1180x820+100+100')
        mock_tdf_self.assert_called_once_with(app, str(dummy_tdf))
        assert app.preview.player_var.get() == 'AlphaPlayer'

    mock_load_config.assert_called_once_with(str(dummy_config))
    mock_load_video.assert_called_once_with(str(dummy_video))


def test_app_set_dirty() -> None:
    """Tests that setting dirty state updates the window title."""
    app = LFDataUIApp()
    # Mock title method to track calls
    app.title = MagicMock()

    # Base title is 'LF Data Video UI Configurator'
    # Initially config_path is None, title should be base title
    app.config_manager.config_path = None
    app._set_dirty(True)
    assert app.is_dirty is True
    app.title.assert_called_with('LF Data Video UI Configurator *')

    app._set_dirty(False)
    assert app.is_dirty is False
    app.title.assert_called_with('LF Data Video UI Configurator')

    # With a config path loaded
    app.config_manager.config_path = 'c:/dummy/my_config.yaml'
    app._set_dirty(True)
    assert app.is_dirty is True
    app.title.assert_called_with(
        'LF Data Video UI Configurator - my_config.yaml *'
    )

    app._set_dirty(False)
    assert app.is_dirty is False
    app.title.assert_called_with(
        'LF Data Video UI Configurator - my_config.yaml'
    )


@patch.object(LFDataUIApp, '_save_preferences')
def test_app_save_config_with_path(mock_save_pref: MagicMock) -> None:
    """Tests saving the configuration file when a path is active."""
    app = LFDataUIApp()
    app.config_manager.config_path = 'c:/dummy/my_config.yaml'
    app.config_manager.save_config = MagicMock()
    app.lbl_status = MagicMock()
    app._set_dirty(True)

    result = app._save_config()

    assert result is True
    app.config_manager.save_config.assert_called_once_with(
        'c:/dummy/my_config.yaml'
    )
    assert app.is_dirty is False
    mock_save_pref.assert_called_once_with(
        config_path='c:/dummy/my_config.yaml'
    )


@patch.object(LFDataUIApp, '_save_config_as')
def test_app_save_config_no_path(mock_save_as: MagicMock) -> None:
    """Tests saving the configuration file when no path is active."""
    app = LFDataUIApp()
    app.config_manager.config_path = None
    mock_save_as.return_value = True

    result = app._save_config()

    assert result is True
    mock_save_as.assert_called_once()


@patch('tkinter.filedialog.asksaveasfilename')
def test_app_save_config_as_cancel(mock_ask: MagicMock) -> None:
    """Tests cancelling the Save As dialog."""
    app = LFDataUIApp()
    mock_ask.return_value = ''

    result = app._save_config_as()

    assert result is False


@patch('tkinter.filedialog.asksaveasfilename')
@patch.object(LFDataUIApp, '_save_preferences')
def test_app_save_config_as_success(
    mock_save_pref: MagicMock,
    mock_ask: MagicMock,
) -> None:
    """Tests successfully saving a configuration with a new path."""
    app = LFDataUIApp()
    app.config_manager.config_path = 'c:/dummy/my_config.yaml'
    app.config_manager.save_config = MagicMock()
    app.lbl_status = MagicMock()
    app._set_dirty(True)
    mock_ask.return_value = 'c:/dummy/new_config.yaml'

    result = app._save_config_as()

    assert result is True
    mock_ask.assert_called_once_with(
        title='Save Configuration File As',
        defaultextension='.yaml',
        filetypes=[('YAML Files', '*.yaml'), ('All Files', '*.*')],
        initialdir='c:/dummy',
        initialfile='my_config.yaml',
    )
    app.config_manager.save_config.assert_called_once_with(
        'c:/dummy/new_config.yaml'
    )
    assert app.config_manager.config_path == 'c:/dummy/new_config.yaml'
    assert app.is_dirty is False
    mock_save_pref.assert_called_once_with(
        config_path='c:/dummy/new_config.yaml'
    )


@patch('tkinter.filedialog.asksaveasfilename')
@patch('threading.Thread')
def test_app_generate_video_does_not_modify_config_path(
    mock_thread: MagicMock,
    mock_ask: MagicMock,
) -> None:
    """Tests that video generation doesn't overwrite active config path."""
    app = LFDataUIApp()
    app.config_manager.tdf_path = 'c:/dummy/game.tdf'
    app.config_manager.config_path = 'c:/dummy/my_config.yaml'
    app.config_manager.save_config = MagicMock()
    app.btn_gen_video = MagicMock()
    app.lbl_status = MagicMock()
    app.preview = MagicMock()
    app.preview.player_var.get.return_value = 'None'

    mock_ask.return_value = 'c:/dummy/output.webm'

    app._generate_video()

    # Assert save_config was called with temporary path
    app.config_manager.save_config.assert_called_once()
    # config_path must remain the original user config path
    assert app.config_manager.config_path == 'c:/dummy/my_config.yaml'
    mock_thread.assert_called_once()


@patch.object(LFDataUIApp, 'destroy')
@patch.object(LFDataUIApp, '_save_preferences')
def test_app_on_close_not_dirty(
    mock_save_pref: MagicMock,
    mock_destroy: MagicMock,
) -> None:
    """Tests that closing when not dirty destroys the window directly."""
    app = LFDataUIApp()
    app.config_manager.config_path = 'c:/dummy/my_config.yaml'
    app.is_dirty = False

    app._on_close()

    mock_destroy.assert_called_once()
    mock_save_pref.assert_called_once()


@patch('tkinter.messagebox.askyesnocancel')
@patch.object(LFDataUIApp, '_save_config')
@patch.object(LFDataUIApp, 'destroy')
@patch.object(LFDataUIApp, '_save_preferences')
def test_app_on_close_dirty_save_yes(
    mock_save_pref: MagicMock,
    mock_destroy: MagicMock,
    mock_save_config: MagicMock,
    mock_ask: MagicMock,
) -> None:
    """Tests closing when dirty, user selects Yes and save succeeds."""
    app = LFDataUIApp()
    app.config_manager.config_path = 'c:/dummy/my_config.yaml'
    app.is_dirty = True
    mock_ask.return_value = True  # Yes
    mock_save_config.return_value = True  # Saved successfully

    app._on_close()

    mock_ask.assert_called_once()
    mock_save_config.assert_called_once()
    mock_save_pref.assert_called_once()
    mock_destroy.assert_called_once()


@patch('tkinter.messagebox.askyesnocancel')
@patch.object(LFDataUIApp, '_save_config')
@patch.object(LFDataUIApp, 'destroy')
@patch.object(LFDataUIApp, '_save_preferences')
def test_app_on_close_dirty_save_yes_fails(
    mock_save_pref: MagicMock,
    mock_destroy: MagicMock,
    mock_save_config: MagicMock,
    mock_ask: MagicMock,
) -> None:
    """Tests closing when dirty, user selects Yes but save fails."""
    app = LFDataUIApp()
    app.config_manager.config_path = 'c:/dummy/my_config.yaml'
    app.is_dirty = True
    mock_ask.return_value = True  # Yes
    mock_save_config.return_value = False  # Save failed

    app._on_close()

    mock_ask.assert_called_once()
    mock_save_config.assert_called_once()
    mock_save_pref.assert_not_called()
    mock_destroy.assert_not_called()


@patch('tkinter.messagebox.askyesnocancel')
@patch.object(LFDataUIApp, '_save_config')
@patch.object(LFDataUIApp, 'destroy')
@patch.object(LFDataUIApp, '_save_preferences')
def test_app_on_close_dirty_discard_no(
    mock_save_pref: MagicMock,
    mock_destroy: MagicMock,
    mock_save_config: MagicMock,
    mock_ask: MagicMock,
) -> None:
    """Tests closing when dirty, user selects No to discard changes."""
    app = LFDataUIApp()
    app.config_manager.config_path = 'c:/dummy/my_config.yaml'
    app.is_dirty = True
    mock_ask.return_value = False  # No/Discard

    app._on_close()

    mock_ask.assert_called_once()
    mock_save_config.assert_not_called()
    mock_save_pref.assert_called_once()
    mock_destroy.assert_called_once()


@patch('tkinter.messagebox.askyesnocancel')
@patch.object(LFDataUIApp, '_save_config')
@patch.object(LFDataUIApp, 'destroy')
@patch.object(LFDataUIApp, '_save_preferences')
def test_app_on_close_dirty_cancel(
    mock_save_pref: MagicMock,
    mock_destroy: MagicMock,
    mock_save_config: MagicMock,
    mock_ask: MagicMock,
) -> None:
    """Tests closing when dirty, user selects Cancel to abort closing."""
    app = LFDataUIApp()
    app.config_manager.config_path = 'c:/dummy/my_config.yaml'
    app.is_dirty = True
    mock_ask.return_value = None  # Cancel

    app._on_close()

    mock_ask.assert_called_once()
    mock_save_config.assert_not_called()
    mock_save_pref.assert_not_called()
    mock_destroy.assert_not_called()
