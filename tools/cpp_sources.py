"""Shared lexical conventions for repository checks (Python 3.9+)."""
from pathlib import Path
import re
import subprocess


SUFFIXES = (".cpp", ".hpp", ".cc", ".cxx", ".h", ".hh", ".hxx", ".inl")
# Preserve quoted literals when stripping comments for include analysis.
TOKENS = re.compile(r'''//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\])*"|'(?:\\.|[^'\\\n])*' ''',
                    re.DOTALL | re.VERBOSE)


def tracked():
    names = subprocess.check_output(["git", "ls-files", "-z"]).decode().split("\0")[:-1]
    return [Path(name) for name in names]
