# Copyright (c) 2027 Bolle - https://github.com/Bolle1987

import hashlib
import os
import re
import stat
import sys
import tempfile

SCRIPTS_DIRECTORY = os.path.dirname (os.path.abspath (__file__))
DEFAULT_PROJECT_DIRECTORY = os.path.abspath (os.path.join (SCRIPTS_DIRECTORY, '..'))

MANUAL_SOURCE_VARIABLE = 'BWALLC_MANUAL_SOURCE'
MANUAL_SOURCE_DEFAULT = os.path.join ('docs', 'manual', 'bwall-manual.html')

class BuildError (Exception):
	pass

def manual_source (project_dir, override=None):
	path = override or os.environ.get (MANUAL_SOURCE_VARIABLE) or os.path.join (project_dir, MANUAL_SOURCE_DEFAULT)

	return os.path.abspath (path)

def require_manual_source (path):
	if not os.path.isfile (path):
		raise BuildError ('The manual source "%s" was not found: pass --manual-source=<file> (or set %s)' % (path, MANUAL_SOURCE_VARIABLE))

def title (text):
	print ()
	print (text + ':')

def success (text):
	print ('[success] - ' + text)

def warning (text):
	print ('[warning] - ' + text)

def failed (text):
	print ('[failed]  - ' + text)

def short_path (path):
	path = os.path.abspath (path)
	return os.path.join (os.path.basename (os.path.dirname (path)), os.path.basename (path))

def sha256_file (path):
	h = hashlib.sha256 ()

	with open (path, 'rb') as fn:
		for chunk in iter (lambda: fn.read (1 << 20), b''):
			h.update (chunk)

	return h.hexdigest ()

def read_bytes (path):
	with open (path, 'rb') as fn:
		return fn.read ()

def clear_readonly (path):
	if os.path.exists (path) and not os.stat (path).st_mode & stat.S_IWRITE:
		os.chmod (path, stat.S_IWRITE | stat.S_IREAD)

def write_atomic (path, data, skip_identical=True):
	if skip_identical and os.path.isfile (path) and read_bytes (path) == data:
		return False

	fd, tmp = tempfile.mkstemp (dir=os.path.dirname (os.path.abspath (path)), prefix=os.path.basename (path) + '.', suffix='.tmp')
	try:
		with os.fdopen (fd, 'wb') as fn:
			fn.write (data)
			fn.flush ()
			os.fsync (fn.fileno ())

		os.replace (tmp, path)
	except BaseException:
		try:
			os.remove (tmp)
		except FileNotFoundError:
			pass
		raise

	return True

def split_lines (text):
	lines = re.split (r'\r\n|\r|\n', text)

	if lines and lines[-1] == '':
		lines.pop ()

	return lines

def decode_utf16 (data):
	if data.startswith (b'\xff\xfe'):
		return data[2:].decode ('utf-16-le')

	if data.startswith (b'\xfe\xff'):
		return data[2:].decode ('utf-16-be')

	return data.decode ('utf-16-le')

def encode_utf16_lines (lines):
	return b'\xff\xfe' + ''.join (line + '\r\n' for line in lines).encode ('utf-16-le')

def encode_utf8_lines (lines):
	return ''.join (line + '\r\n' for line in lines).encode ('utf-8')

def read_github_names (project_dir):
	path = os.path.join (project_dir, 'src', 'app.h')

	if not os.path.isfile (path):
		return None

	user = repo = None

	for line in split_lines (read_bytes (path).decode ('utf-8')):
		m = re.match (r'#define APP_GITHUB_(USER|REPO) L"([^"]*)"', line)

		if m and m.group (1) == 'USER' and user is None:
			user = m.group (2)
		elif m and m.group (1) == 'REPO' and repo is None:
			repo = m.group (2)

	if user is None or repo is None:
		return None

	return user, repo

def parse_options (argv, names):
	import argparse

	parser = argparse.ArgumentParser (add_help=False)

	for option, kwargs in names:
		parser.add_argument (option, **kwargs)

	return parser.parse_args (argv)

def run_main (main):
	try:
		code = main ()
	except BuildError as e:
		failed (str (e))
		code = 1
	except Exception as e:
		failed ('%s: %s' % (type (e).__name__, e))
		code = 1

	sys.exit (code or 0)
