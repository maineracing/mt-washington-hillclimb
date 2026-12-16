"""Generate a portable local dashboard from checked solver summaries."""
from pathlib import Path
import json


def publish(folder,results):
    page=folder/'index.html'
    template=Path(__file__).with_name('load.html').read_text(encoding='utf8')
    page.write_text(template.replace('__MEASUREMENTS__',json.dumps(
        results,allow_nan=False,separators=(',',':')).replace('<','\\u003c')),encoding='utf8')
    return page
