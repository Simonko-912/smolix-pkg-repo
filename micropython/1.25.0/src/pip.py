"""Command-line entry point for the Smolix MicroPython package installer."""

import sys

from mip import install, list_installed, main

if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
