# VERSION: 1.57

# Author:
#  Fabien Devaux <fab AT gnux DOT info>
# Contributors:
#  Christophe Dumez <chris@qbittorrent.org> (qbittorrent integration)
#  Thanks to gab #gcu @ irc.freenode.net (multipage support on PirateBay)
#  Thanks to Elias <gekko04@users.sourceforge.net> (torrentreactor and isohunt search engines)

# Redistribution and use in source and binary forms, with or without
# modification, are permitted provided that the following conditions are met:
#
#    * Redistributions of source code must retain the above copyright notice,
#      this list of conditions and the following disclaimer.
#    * Redistributions in binary form must reproduce the above copyright
#      notice, this list of conditions and the following disclaimer in the
#      documentation and/or other materials provided with the distribution.
#    * Neither the name of the author nor the names of its contributors may be
#      used to endorse or promote products derived from this software without
#      specific prior written permission.
#
# THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
# AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
# IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
# ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT OWNER OR CONTRIBUTORS BE
# LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
# CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
# SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
# INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
# CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
# ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
# POSSIBILITY OF SUCH DAMAGE.

import importlib
import logging
import multiprocessing as MP
import os
import pathlib
import sys
import urllib.parse
import xml.etree.ElementTree as ET
from abc import ABC, abstractmethod
from collections.abc import Iterable
from enum import Enum
from glob import glob
from typing import Optional

# qbt tend to run this script in 'isolate mode' so append the current path manually
_current_path = str(pathlib.Path(__file__).parent.resolve())
if _current_path not in sys.path:
    sys.path.append(_current_path)

logging.basicConfig(
    format="{levelname} | {message} | {pathname}:{lineno}",
    style="{",
    stream=sys.stderr
)
_logger = logging.getLogger(__name__)

import helpers

# enable SOCKS proxy for all plugins by default
helpers.enable_socks_proxy(True)

Category = Enum('Category', ['all', 'anime', 'books', 'games', 'movies', 'music', 'pictures', 'software', 'tv'])

EngineModuleName = str  # the filename of the engine plugin


class Engine(ABC):
    """
    The base class for a search engine

    An engine must implement a ``search()`` method taking a **space-free** string
    as argument (for example ``family+guy``)

    If the site requires special handling for downloading .torrent files, then a
    customized ``download_torrent()`` method must be implemented. For example:
    .. code-block:: python

        def download_torrent(self, url: str) -> None:
            print(helpers.download_file(url))

    """

    name: str
    url: str
    supported_categories: dict[str, str]

    @abstractmethod
    def search(self, query: str, category: str = Category.all.name) -> None:
        """
        Run the search query

        Usually it would call ``novaprinter.prettyPrinter()`` with a ``dict`` as an argument
        (or actually ``novaprinter.SearchResults``).
        Refer to ``novaprinter.SearchResults`` for the keys.

        When printing the search results, it is recommended to list the results by decreasing
        number of seeds, or some other criteria that is sensible to the end user.
        """

        #novaprinter.prettyPrinter()
        raise NotImplementedError


# global state
_engine_dict: dict[EngineModuleName, Optional[type[Engine]]] = {}


def _list_engines() -> list[EngineModuleName]:
    """
    List all engines

    Including broken engines that might fail on import.

    :return: A list of all engines' module name
    """

    names: list[EngineModuleName] = []

    for engine_path in glob(os.path.join(os.path.dirname(__file__), 'engines', '*.py')):
        engine_module_name = os.path.basename(engine_path).split('.')[0].strip()
        if len(engine_module_name) == 0 or engine_module_name.startswith('_'):
            continue
        names.append(engine_module_name)

    return sorted(names)


def _import_engine(engine_module_name: EngineModuleName) -> Optional[type[Engine]]:
    if engine_module_name in _engine_dict:
        return _engine_dict[engine_module_name]

    # when import fails, return `None`
    engine_class = None
    try:
        # import engines.[engine_module_name]
        engine_module = importlib.import_module(f"engines.{engine_module_name}")
        engine_class = getattr(engine_module, engine_module_name)
    except Exception:
        _logger.exception(f"Import engine error. Engine name: '{engine_module_name}'.")

    _engine_dict[engine_module_name] = engine_class
    return engine_class


def _get_capabilities(engines: Iterable[EngineModuleName]) -> str:
    """
    Return capabilities in XML format

    For example:
    .. code-block:: xml

        <capabilities>
          <engine_module_name>
            <name>long name</name>
            <url>http://example.com</url>
            <categories>movies music games</categories>
          </engine_module_name>
        </capabilities>

    """

    capabilities_element = ET.Element('capabilities')

    for engine_module_name in engines:
        engine_class = _import_engine(engine_module_name)
        if engine_class is None:
            continue

        engine_module_element = ET.SubElement(capabilities_element, engine_module_name)

        ET.SubElement(engine_module_element, 'name').text = engine_class.name
        ET.SubElement(engine_module_element, 'url').text = engine_class.url

        supported_categories: set[str] = set()
        if hasattr(engine_class, "supported_categories"):
            for cat in engine_class.supported_categories:
                if cat in Category.__members__:
                    if cat != Category.all.name:
                        supported_categories.add(cat)
                else:
                    _logger.error(f"Search engine has invalid category. Search engine: '{engine_class.name}'. Invalid category: '{cat}'.")
        ET.SubElement(engine_module_element, 'categories').text = " ".join(sorted(supported_categories))

    ET.indent(capabilities_element)
    return ET.tostring(capabilities_element, 'unicode')


def _get_process_limit() -> int:
    """
    Get the process limit from the manager side

    :return: The process limit count
    """

    try:
        default_limit = MP.cpu_count()
    except NotImplementedError:
        default_limit = 1

    limit_str = os.environ.get("QBT_SEARCH_PROCESS_LIMIT")
    if limit_str is None:
        return default_limit

    try:
        limit = int(limit_str)
    except ValueError:
        return default_limit

    return limit if limit > 0 else default_limit


def _run_search(search_params: tuple[type[Engine], str, Category]) -> bool:
    """
    Run search in engine

    :param search_params: A tuple with engine, query and category.
    :return: ``False`` if any exceptions occurred. ``True`` otherwise.
    """

    engine_class, what, cat = search_params
    try:
        engine = engine_class()
        # avoid exceptions due to invalid category
        if hasattr(engine, 'supported_categories'):
            if cat.name in engine.supported_categories:
                engine.search(what, cat.name)
        else:
            engine.search(what)
        return True
    except Exception:
        _logger.exception("Search error.")
        return False


if __name__ == "__main__":
    def main() -> int:
        # https://docs.python.org/3/library/sys.html#sys.exit
        class ExitCode(Enum):
            OK = 0
            AppError = 1
            ArgError = 2

        found_engines = _list_engines()

        prog_name = sys.argv[0]
        prog_usage = (f"Usage: {prog_name} all|engine1[,engine2]* <category> <keywords>\n"
                      f"To list available engines: {prog_name} --capabilities [--names]\n"
                      f"Found engines: {','.join(found_engines)}")

        if "--capabilities" in sys.argv:
            if "--names" in sys.argv:
                print(",".join(e for e in found_engines if _import_engine(e) is not None))
                return ExitCode.OK.value

            print(_get_capabilities(found_engines))
            return ExitCode.OK.value
        elif len(sys.argv) < 4:
            print(prog_usage, file=sys.stderr)
            return ExitCode.ArgError.value

        # get unique engines
        engs = {arg.strip().lower() for arg in sys.argv[1].split(',')}
        engines = found_engines if 'all' in engs else [e for e in found_engines if e in engs]

        cat = sys.argv[2].lower()
        try:
            category = Category[cat]
        except KeyError:
            _logger.error(f"Invalid category: '{cat}'.")
            return ExitCode.ArgError.value

        what = urllib.parse.quote(' '.join(sys.argv[3:]))
        params = ((engine_class, what, category) for e in engines if (engine_class := _import_engine(e)) is not None)
        process_limit = max(min(len(engines), _get_process_limit()), 1)

        search_success = False
        # cannot use `forkserver` as it will interfere with `helpers.enable_socks_proxy()`
        with MP.get_context("spawn").Pool(process_limit) as pool:
            search_success = all(pool.map(_run_search, params))

        return ExitCode.OK.value if search_success else ExitCode.AppError.value

    sys.exit(main())
