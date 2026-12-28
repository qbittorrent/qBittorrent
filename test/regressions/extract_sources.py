"""Compile the affected production methods unchanged in a Qt-only test harness."""

from pathlib import Path
import re
import subprocess
import sys


def read_source(root, relative_path, revision):
    if revision:
        return subprocess.check_output(
            ["git", "show", f"{revision}:{relative_path}"], cwd=root
        ).decode("utf-8")
    return (root / relative_path).read_text(encoding="utf-8")


def extract_function(source, signature, relative_path):
    start = source.index(signature + "\n{\n")
    end = source.index("\n}\n", start) + len("\n}\n")
    line = source.count("\n", 0, start) + 1
    return f'#line {line} "{relative_path}"\n{source[start:end]}\n'


def main():
    root, output = map(Path, sys.argv[1:3])
    revision = sys.argv[3] if len(sys.argv) > 3 else ""
    rss_path = "src/base/rss/rss_session.cpp"
    rss = read_source(root, rss_path, revision)
    initializer = re.search(r"^    , (m_storeRefreshInterval\(.*\))$", rss, re.MULTILINE)
    if initializer is None:
        raise RuntimeError("Cannot locate the RSS refresh interval initializer")

    # Only startup wiring is supplied by the fixture; the initializer and all
    # scheduling/validation methods below are taken verbatim from production.
    rss_code = "Session::Session()\n    : " + initializer[1] + "\n{\n"
    rss_code += "    m_refreshTimer.setSingleShot(true);\n"
    rss_code += "    connect(&m_refreshTimer, &QTimer::timeout, this, &Session::refresh);\n}\n"
    for signature in (
        "int Session::refreshInterval() const",
        "void Session::setRefreshInterval(const int refreshInterval)",
        "void Session::refresh()",
        "std::chrono::system_clock::time_point Session::refreshFeed(Feed *feed, const std::chrono::system_clock::time_point &currentTimepoint)",
    ):
        rss_code += extract_function(rss, signature, rss_path)

    web_path = "src/webui/webapplication.cpp"
    web = read_source(root, web_path, revision)
    web_code = "\n".join(
        re.search(rf"^const QString {name} = .*;$", web, re.MULTILINE)[0]
        for name in ("PUBLIC_FOLDER", "PRIVATE_FOLDER", "INDEX_HTML")
    ) + "\n"
    web_code += extract_function(
        web,
        "void WebApplication::sendWebUIFile(const Http::HeaderMap &commonHeaders, Http::ResponseWriter &responseWriter)",
        web_path,
    )

    output.mkdir(parents=True, exist_ok=True)
    (output / "rss_methods.inc").write_text(rss_code, encoding="utf-8")
    (output / "webui_methods.inc").write_text(web_code, encoding="utf-8")


if __name__ == "__main__":
    main()
