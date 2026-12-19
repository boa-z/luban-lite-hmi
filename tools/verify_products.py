'''在独立构建目录中运行一个或多个 Product 的本地主机回归。'''
import argparse
import os
from pathlib import Path
import subprocess
import tempfile
import xml.etree.ElementTree as ET

FRAMEWORK = Path(__file__).resolve().parents[1]


def verify(product, args):
    profile = 'protocol' if args.no_ui else 'sdl'
    build = args.build_root / (product.name + '-' + profile)
    report = build / 'ctest.xml'
    if not (product / 'product' / 'sources.json').is_file():
        raise ValueError('Missing product/sources.json in ' + str(product))

    build.mkdir(parents=True, exist_ok=True)
    if report.exists():
        report.unlink()

    configure = ['cmake', '-S', str(FRAMEWORK), '-B', str(build), '-G', 'Ninja',
                 '-DHMI_PRODUCT_ROOT=' + product.as_posix(), '-DBUILD_TESTING=ON',
                 '-DHMI_BUILD_UI=' + ('OFF' if args.no_ui else 'ON')]
    if args.sdl2_dir:
        configure.append('-DSDL2_DIR=' + args.sdl2_dir.resolve().as_posix())
    subprocess.run(configure, check=True)
    subprocess.run(['cmake', '--build', str(build), '--parallel', str(args.jobs)], check=True)
    command = ['ctest', '--test-dir', str(build), '--output-on-failure', '--no-tests=error',
               '--output-junit', str(report), '-j', str(args.jobs)]
    if args.match:
        command.extend(['-R', args.match])
    result = subprocess.run(command, env=dict(os.environ, SDL_VIDEODRIVER='dummy'))
    if not report.is_file():
        raise ValueError('CTest produced no report')
    cases = ET.parse(report).findall('.//testcase')
    if not cases:
        raise ValueError('No matching tests')
    failed = [case.get('name') for case in cases
              if case.find('failure') is not None or case.find('error') is not None]
    skipped = [case.get('name') for case in cases if case.find('skipped') is not None]
    passed = len(cases) - len(failed) - len(skipped)
    print('Report:', report, flush=True)
    details = f'{passed} passed, {len(failed)} failed, {len(skipped)} skipped'
    if failed:
        details += ' | failed: ' + ', '.join(failed)
    if skipped:
        details += ' | skipped: ' + ', '.join(skipped)
    return result.returncode == 0 and not failed and passed > 0, details


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('products', nargs='+', type=Path)
    parser.add_argument('--build-root', type=Path, default=Path(tempfile.gettempdir()))
    parser.add_argument('--no-ui', action='store_true')
    parser.add_argument('--sdl2-dir', type=Path)
    parser.add_argument('-j', '--jobs', type=int, default=3)
    parser.add_argument('-R', '--match', help='CTest regular expression')
    args = parser.parse_args()
    if args.jobs < 1:
        parser.error('jobs must be positive')
    args.build_root = args.build_root.resolve()
    products = [path.resolve() for path in args.products]
    if len({os.path.normcase(path.name) for path in products}) != len(products):
        parser.error('Use distinct product directory names for separate build directories')

    results = []
    for product in products:
        print('Testing', product, flush=True)
        try:
            success, details = verify(product, args)
        except (OSError, ValueError, subprocess.CalledProcessError, ET.ParseError) as error:
            success, details = False, str(error)
        results.append((product.name, success, details))

    for name, success, details in results:
        print('PASS' if success else 'FAIL', name, details)
    return 0 if all(success for _, success, _ in results) else 1


if __name__ == '__main__':
    raise SystemExit(main())
