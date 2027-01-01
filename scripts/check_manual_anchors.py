# Copyright (c) 2027 Bolle - https://github.com/Bolle1987

import os
import re
import sys

from build_common import (BuildError, DEFAULT_PROJECT_DIRECTORY, failed, manual_source, parse_options,
	read_bytes, require_manual_source, success)

HELP_SOURCE_PATH = os.path.join ('src', 'ui', 'help.c')

LANGUAGES = ('en', 'de')

def read_help_anchors (source_text):
	m = re.search (r'^static CONST HELP_ANCHOR s_help_anchors\[\] = \{(.*?)\n\};', source_text, re.DOTALL | re.MULTILINE)

	if not m:
		raise BuildError ('the table s_help_anchors was not found in %s' % HELP_SOURCE_PATH)

	anchors = []

	for line in m.group (1).splitlines ():
		line = line.strip ()

		if not line or line.startswith ('//'):
			continue

		entry = re.match (r'^\{HELP_CONTEXT_\w+, \w+, L"([^"]+)"\},$', line)

		if not entry:
			raise BuildError ('unexpected line in s_help_anchors: %s' % line)

		anchors.append (entry.group (1))

	if not anchors:
		raise BuildError ('s_help_anchors is empty')

	return anchors

def without_bwall_only (manual_text):
	text = re.sub (r'^[ \t]*<!-- bwall-only -->[ \t]*\r?\n.*?^[ \t]*<!-- /bwall-only -->[ \t]*\r?\n', '', manual_text, flags=re.MULTILINE | re.DOTALL)

	return re.sub (r'<!-- bwall-only -->.*?<!-- /bwall-only -->', '', text, flags=re.DOTALL)

def missing_anchors (manual_text, anchors):
	ids = set (re.findall (r'\sid="([^"]+)"', without_bwall_only (manual_text)))

	return ['%s-%s' % (language, anchor) for anchor in sorted (set (anchors)) for language in LANGUAGES if '%s-%s' % (language, anchor) not in ids]

def check (project_dir, manual_path):
	require_manual_source (manual_path)

	anchors = read_help_anchors (read_bytes (os.path.join (project_dir, HELP_SOURCE_PATH)).decode ('utf-8-sig'))
	missing = missing_anchors (read_bytes (manual_path).decode ('utf-8-sig'), anchors)

	for name in missing:
		failed ('F1 anchor of %s: no id "%s" in "%s"' % (HELP_SOURCE_PATH.replace ('\\', '/'), name, manual_path))

	if missing:
		raise BuildError ('check_manual_anchors: %d id(s) missing' % len (missing))

	success ('check_manual_anchors: all %d F1 anchors in both languages of "%s"' % (len (set (anchors)), manual_path))

def main ():
	args = parse_options (sys.argv[1:], [
		('--project-dir', {'default': DEFAULT_PROJECT_DIRECTORY}),
		('--manual-source', {'default': None}),
	])

	root = os.path.abspath (args.project_dir)

	try:
		check (root, manual_source (root, args.manual_source))
	except (OSError, BuildError) as e:
		failed (str (e))
		return 1

	return 0

if __name__ == '__main__':
	sys.exit (main ())
