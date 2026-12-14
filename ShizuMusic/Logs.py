"""Console and rotating file logging for ShizuMusic."""
import logging
import os
from logging.handlers import RotatingFileHandler


def setup_logging():
    root = logging.getLogger()
    if getattr(root, '_shizu_configured', False):
        return logging.getLogger('ShizuMusic')
    formatter = logging.Formatter('[%(asctime)s - %(levelname)s] - %(name)s: %(message)s', '%d-%b-%y %H:%M:%S')
    handlers = [logging.StreamHandler()]
    try:
        handlers.append(RotatingFileHandler('log.txt', maxBytes=10 * 1024 * 1024, backupCount=5, encoding='utf-8'))
    except OSError:
        pass
    for handler in handlers:
        handler.setFormatter(formatter)
        root.addHandler(handler)
    root.setLevel(getattr(logging, os.getenv('LOG_LEVEL', 'INFO').upper(), logging.INFO))
    for name in ('httpx', 'pymongo', 'pyrogram', 'pytgcalls', 'ntgcalls'):
        logging.getLogger(name).setLevel(logging.WARNING)
    root._shizu_configured = True
    return logging.getLogger('ShizuMusic')
