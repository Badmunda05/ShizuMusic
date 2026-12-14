"""ShizuMusic process entry point."""
import logging
import runpy


def main():
    try:
        runpy.run_module('ShizuMusic', run_name='__main__', alter_sys=True)
    except KeyboardInterrupt:
        logging.getLogger('ShizuMusic').info('Shutdown requested')
    except Exception:
        logging.getLogger('ShizuMusic').exception('Fatal startup/runtime error')
        raise SystemExit(1)


if __name__ == '__main__':
    main()
