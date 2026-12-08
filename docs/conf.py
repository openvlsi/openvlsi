import os
import sys

project = "OpenVLSI"
author = "the Libre Design Automation Project"
copyright = "2026, the Libre Design Automation Project"
version = "0.1.0"
release = "0.1.0"
language = "en"

extensions = [
    "myst_parser",
    "sphinx.ext.autodoc",
    "sphinx_copybutton",
    "sphinxcontrib.mermaid",
]

# The procedural layout runner is a standalone script under assets/. Put it on
# sys.path so autodoc can import the builder classes for the API reference.
_docs_dir = os.path.dirname(os.path.abspath(__file__))
_runner_dir = os.path.join(os.path.dirname(_docs_dir), "assets", "layout")
if _runner_dir not in sys.path:
    sys.path.insert(0, _runner_dir)

autodoc_member_order = "bysource"
autodoc_preserve_defaults = True

source_suffix = {
    ".rst": "restructuredtext",
    ".md": "markdown",
}
master_doc = "index"

myst_enable_extensions = [
    "colon_fence",
    "deflist",
    "fieldlist",
]
myst_heading_anchors = 3

# Render Mermaid diagrams client-side. The palette follows the Furo theme:
# neutral gray in light mode, dark surfaces in dark mode.
mermaid_version = "11.12.1"
mermaid_light_theme = "neutral"
mermaid_dark_theme = "dark"
mermaid_width = "100%"
mermaid_height = "auto"
mermaid_fullscreen = False
mermaid_init_config = {
    "startOnLoad": False,
    # Keep each diagram at its natural width and let wide diagrams scroll
    # inside their figure instead of shrinking the labels.
    "flowchart": {"useMaxWidth": False},
}

templates_path = ["_templates"]
exclude_patterns = [
    "_build",
    "Thumbs.db",
    ".DS_Store",
    # Work-in-progress proposals; keep them in the repository but out of the
    # published documentation until they are accepted.
    "developer/proposals/*.md",
]

html_theme = "furo"
html_static_path = ["_static"]
html_css_files = ["custom.css"]
html_title = "OpenVLSI"
html_favicon = "logo.svg"
html_theme_options = {
    # OpenVLSI brand palette: accent red, neutral gray, near-black ink.
    "light_css_variables": {
        "color-brand-primary": "#ff002b",
        "color-brand-content": "#d10023",
        "color-brand-visited": "#a3001c",
        "color-highlight-on-target": "#ffe3e8",
        "color-code-background": "#f6f6f6",
        "color-code-foreground": "#1a1a1a",
    },
    "dark_css_variables": {
        "color-brand-primary": "#ff002b",
        "color-brand-content": "#ff5c73",
        "color-brand-visited": "#ff6680",
        "color-highlight-on-target": "#4a1018",
        "color-code-background": "#242424",
        "color-code-foreground": "#f2f2f2",
    },
    "light_logo": "logo.svg",
    "dark_logo": "logo_dark.svg",
    "sidebar_hide_name": False,
    "navigation_with_keys": True,
    "top_of_page_buttons": ["view", "edit"],
    "source_repository": "https://github.com/openvlsi/openvlsi",
    "source_branch": "main",
    "source_directory": "docs/",
}
