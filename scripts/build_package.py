# Copyright (c) 2027 Bolle - https://github.com/Bolle1987

import errno
import os
import re
import shutil
import subprocess
import sys
import tempfile
import zipfile

from build_common import (BuildError, DEFAULT_PROJECT_DIRECTORY, SCRIPTS_DIRECTORY, manual_source, parse_options, read_bytes,
	require_manual_source, run_main, sha256_file, success, title, warning, write_atomic)
import check_manual_anchors

# empty: the portable programs of a folder share portable.dat, each adds its own line itself
PORTABLE_MARKER = b''

# the icon files keep the family name, whatever the short name of the program
APP_ICON_PATH = os.path.join ('src', 'res', 'img', 'bwall.ico')

VERSION_PATTERN = re.compile (r'^(\d+)\.(\d+)\.(\d+)(-[0-9A-Za-z.-]+)?$')

PROGRAM_PATH = os.path.join ('build', 'release')

APP_HEADER_PATH = os.path.join ('src', 'app.h')

# VS_FIXEDFILEINFO: dwSignature 0xFEEF04BD and dwStrucVersion 0x00010000, little endian
FIXED_FILE_INFO_SIGNATURE = b'\xbd\x04\xef\xfe\x00\x00\x01\x00'

SIGNING_KEY_FINGERPRINT = '32FFC32C8C06FD084DF279EE5298917EFAF83A05'

def notices_name (short):
	return short + '-THIRD-PARTY-NOTICES.txt'

def license_name (short):
	return short + '-License.txt'
NOTICES_FILE = 'THIRD-PARTY-NOTICES.md'
NOTICES_SECTIONS = ('Translations', 'Blocklists', 'Installer')
NOTICES_LEFT_OUT = ('Works in bwallc.exe',)
LICENSES_PATH = os.path.join ('src', 'res', 'licenses')

# name, note, copyright, license, source, license files
WORKS = [
	('strnatcmp natural order comparison', 'modified Windows/UTF-16 adaptation in src/lib/rstr.c',
		'Copyright (C) 2000, 2004 by Martin Pool <mbp sourcefrog net>', 'Zlib', 'https://sourcefrog.net/projects/natsort/', [os.path.join (LICENSES_PATH, 'natsort', 'LICENSE.txt')]),
	('simplewall', 'bwall classic is based on simplewall 3.9.1 and contains its code and that of its routine library (src\\lib), with parts by dmex',
		'Copyright (c) 2016-2026 Henry++', 'GPL-3.0', 'https://github.com/henrypp/simplewall', ['LICENSE']),
	('FatCow Farm-Fresh Web Icons 3.9.2', 'icons of the toolbar, menus and dialogs; the grey versions are the greyscale icons of the set, some variants are modified',
		'(c) Copyright 2009-2014 FatCow Web Hosting', 'CC BY 3.0 US', 'http://www.fatcow.com/free-icons', [os.path.join (LICENSES_PATH, 'fatcow', 'LICENSE.txt')]),
	('IANA Service Name and Transport Protocol Port Number Registry', 'the service names next to port numbers, with own names and additions',
		'Internet Assigned Numbers Authority (IANA)', 'CC0-1.0', 'https://www.iana.org/assignments/service-names-port-numbers/', [os.path.join (LICENSES_PATH, 'iana', 'LICENSE.txt')]),
]

def read_app_header (root):
	path = os.path.join (root, APP_HEADER_PATH)

	if not os.path.isfile (path):
		raise BuildError ('Not found: "%s"' % path)

	text = read_bytes (path).decode ('utf-8-sig')

	header = re.search (r'^#define APP_VERSION L"([^"]*)"', text, re.MULTILINE)
	resource = re.search (r'^#define APP_VERSION_RES ([0-9, ]+?)\s*$', text, re.MULTILINE)

	return (header.group (1) if header else None, resource.group (1).replace (' ', '') if resource else None)

def read_file_version (path):
	data = read_bytes (path)
	found = set ()
	start = data.find (FIXED_FILE_INFO_SIGNATURE)

	while start != -1 and start + 16 <= len (data):
		ms = int.from_bytes (data[start + 8:start + 12], 'little')
		ls = int.from_bytes (data[start + 12:start + 16], 'little')
		found.add ('%d.%d.%d.%d' % (ms >> 16, ms & 0xFFFF, ls >> 16, ls & 0xFFFF))
		start = data.find (FIXED_FILE_INFO_SIGNATURE, start + 1)

	if len (found) > 1:
		raise BuildError ('"%s" has more than one file version: %s' % (path, ', '.join (sorted (found))))

	return found.pop () if found else None

def check_versions (root, version, exe):
	header, resource = read_app_header (root)

	if not header:
		raise BuildError ('APP_VERSION not found in %s' % APP_HEADER_PATH)

	m = VERSION_PATTERN.match (header)

	if not m or m.group (4):
		raise BuildError ('%s: APP_VERSION must be X.Y.Z: "%s"' % (APP_HEADER_PATH, header))

	expected = '%s,%s,%s,0' % m.group (1, 2, 3)

	if resource != expected:
		raise BuildError ('%s: APP_VERSION_RES must be %s for APP_VERSION %s, not %s' % (APP_HEADER_PATH, expected, header, resource))

	if not os.path.isfile (exe):
		raise BuildError ('Not found: "%s"' % exe)

	file_version = read_file_version (exe)
	expected = expected.replace (',', '.')

	if file_version != expected:
		raise BuildError ('"%s" has the file version %s, %s has %s: build it again' % (exe, file_version or 'none', APP_HEADER_PATH, header))

	if version != header:
		if not VERSION_PATTERN.match (version).group (4):
			raise BuildError ('--version=%s, but the sources and the exe carry %s' % (version, header))

		warning ('Test build %s: the program reports %s' % (version, header))

	success ('Sources and exe carry %s' % header)

def remove_tree (path):
	if os.path.isdir (path):
		shutil.rmtree (path)

def empty_folder (path):
	os.makedirs (path, exist_ok=True)

	for name in os.listdir (path):
		full = os.path.join (path, name)

		if os.path.isdir (full) and not os.path.islink (full):
			shutil.rmtree (full)
		else:
			os.remove (full)

def clean_program (program_dir):
	for name in ('logs', 'blocklist'):
		remove_tree (os.path.join (program_dir, name))

def write_offline_manual (source, target):
	run_tool (['powershell.exe', '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', os.path.join (SCRIPTS_DIRECTORY, 'write_offline_manual.ps1'),
		'-Source', source, '-Target', target])

def read_license_text (path):
	text = read_bytes (path).decode ('utf-8-sig', 'replace')

	return '\r\n'.join (line.rstrip () for line in text.strip ().splitlines ())

def repository_notices (root):
	path = os.path.join (root, NOTICES_FILE)

	if not os.path.isfile (path):
		raise BuildError ('Not found: "%s"' % path)

	sections = {}

	for part in read_license_text (path).split ('\r\n## ')[1:]:
		name, _, body = part.partition ('\r\n')

		if name not in NOTICES_SECTIONS + NOTICES_LEFT_OUT:
			raise BuildError ('"%s" has an unknown section "%s": add it to NOTICES_SECTIONS or NOTICES_LEFT_OUT' % (path, name))

		if name in sections:
			raise BuildError ('"%s" has the section "%s" twice' % (path, name))

		if not body.strip ():
			raise BuildError ('"%s" has nothing in the section "%s"' % (path, name))

		sections[name] = body

	missing = [n for n in NOTICES_SECTIONS if n not in sections]

	if missing:
		raise BuildError ('"%s" has no section %s' % (path, ', '.join (missing)))

	return [[n, *sections[n].rstrip ().split ('\r\n')] for n in NOTICES_SECTIONS]

def third_party_notices (root, short):
	texts = {}
	order = []

	def refer (path, origin):
		text = read_license_text (path)
		name = os.path.basename (path)

		if text not in texts:
			texts[text] = len (texts) + 1
			order.append ((text, '%s: %s' % (origin, name)))

		return '[%d] %s' % (texts[text], name)

	out = [
		'%s - third-party notices' % short,
		'',
		'%s.exe contains the following works of others. For each: copyright, license, source and' % short,
		'the license texts; identical texts are listed once at the end.',
		'',
	]

	for name, note, holder, terms, source, paths in WORKS:
		files = [os.path.join (root, p) for p in paths]

		for f in files:
			if not os.path.isfile (f):
				raise BuildError ('No license text for %s: "%s" was not found' % (name, f))

		out += [name, '  ' + note, '  ' + holder, '  License: ' + terms, '  Source: ' + source]
		out.append ('  License texts: ' + ', '.join (refer (f, name) for f in files))
		out.append ('')

	for lines in repository_notices (root):
		out += lines + ['']

	out += ['=' * 78, 'License texts', '=' * 78]

	for i, (text, origin) in enumerate (order, 1):
		out += ['', '[%d] from %s' % (i, origin), '-' * 78, text]

	return '\r\n'.join (out) + '\r\n'

def stage_portable (root, short, stage_dir, notices, manual=None):
	program_dir = os.path.join (root, PROGRAM_PATH)
	bin_dir = os.path.join (root, 'bin')

	empty_folder (stage_dir)

	exe = os.path.join (program_dir, short + '.exe')

	if not os.path.isfile (exe):
		raise BuildError ('Not found: "%s"' % exe)

	names = []

	def add (source, name, required):
		if not os.path.isfile (source):
			if required:
				raise BuildError ('Not found: "%s"' % source)

			warning ('%s was not found' % name)
			return

		shutil.copyfile (source, os.path.join (stage_dir, name))
		names.append (name)

	add (exe, short + '.exe', True)
	add (os.path.join (bin_dir, short + '.lng'), short + '.lng', False)

	# named after the exe: the program looks for it by that name
	manual = manual or manual_source (root)
	manual_name = short + '-manual.html'

	require_manual_source (manual)
	write_offline_manual (manual, os.path.join (stage_dir, manual_name))
	names.append (manual_name)

	with open (os.path.join (stage_dir, 'portable.dat'), 'wb') as fn:
		fn.write (PORTABLE_MARKER)

	names.append ('portable.dat')

	add (os.path.join (bin_dir, 'License.txt'), license_name (short), False)

	with open (os.path.join (stage_dir, notices_name (short)), 'wb') as fn:
		fn.write (notices.encode ('utf-8'))

	names.append (notices_name (short))

	return names

def make_zip (stage_dir, names, zip_path):
	tmp = zip_path + '.tmp'

	with zipfile.ZipFile (tmp, 'w', zipfile.ZIP_DEFLATED, compresslevel=9) as zf:
		for name in names:
			zf.write (os.path.join (stage_dir, name), name)

	os.replace (tmp, zip_path)

def extract_icon_png (ico_path, size):
	# an .ico stores the size 256 as 0
	data = read_bytes (ico_path)
	count = int.from_bytes (data[4:6], 'little')

	for i in range (count):
		entry = data[6 + 16 * i:22 + 16 * i]
		length = int.from_bytes (entry[8:12], 'little')
		offset = int.from_bytes (entry[12:16], 'little')
		frame = data[offset:offset + length]

		if entry[0] == size and frame.startswith (b'\x89PNG'):
			return frame

	return None

def find_iscc ():
	candidates = [os.path.join (os.environ.get ('LOCALAPPDATA', ''), 'Programs', 'Inno Setup 7', 'ISCC.exe')]

	for variable in ('ProgramFiles(x86)', 'ProgramFiles'):
		if os.environ.get (variable):
			candidates.append (os.path.join (os.environ[variable], 'Inno Setup 7', 'ISCC.exe'))

	for path in candidates:
		if os.path.isfile (path):
			return path

	return shutil.which ('ISCC')

def run_tool (args):
	print ('> ' + subprocess.list2cmdline (args))

	result = subprocess.run (args, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
	output = result.stdout.decode ('utf-8', 'replace') if result.stdout else ''

	if result.returncode != 0:
		print (output)
		raise BuildError ('%s ended with exit code %d' % (os.path.basename (args[0]), result.returncode))

	return output

def write_installer_messages (iscc, installer, target):
	compiler_dir = os.path.dirname (iscc)
	languages = re.findall (r'^Name: "([^"]+)"; MessagesFile: "compiler:([^"]+)"', read_bytes (installer).decode ('utf-8-sig'), re.M)
	lines = ['[Messages]']

	for language, filename in languages:
		text = read_bytes (os.path.join (compiler_dir, filename)).decode ('utf-8-sig')
		messages = re.search (r'^\[Messages\]\s*$(.*?)(?=^\[|\Z)', text, re.M | re.S)

		if messages is None:
			raise BuildError ('Missing [Messages] in "%s"' % filename)

		for line in messages[1].splitlines ():
			key, sep, value = line.strip ().partition ('=')

			if not sep or key.startswith (';'):
				continue

			pattern = r'[^\S\r\n]*(?:\.{3,}|\u2026)' if language == 'de' else r'\.{3,}'
			updated = re.sub (pattern, '\u2026', value)

			if updated != value:
				lines.append ('%s.%s=%s' % (language, key, updated))

	write_atomic (target, ('\r\n'.join (lines) + '\r\n').encode ('utf-8-sig'))

def build_installer (root, name, short, version, numeric, stage_dir, out_dir, setup_path):
	iscc = find_iscc ()

	if not iscc:
		raise BuildError ('ISCC.exe (Inno Setup 7) was not found: install it (winget install JRSoftware.InnoSetup.7) or pass --name= to skip the installer')

	icon = os.path.join (root, APP_ICON_PATH)
	installer = os.path.join (SCRIPTS_DIRECTORY, 'installer.iss')
	messages = os.path.join (os.path.dirname (stage_dir), 'installer-messages.iss')
	write_installer_messages (iscc, installer, messages)

	defines = {
		'AppName': name,
		'AppNameShort': short,
		'AppVersion': version,
		'AppVersionNumeric': numeric,
		'FilesDir': stage_dir,
		'AppIcon': icon,
		'InstallerMessages': messages,
	}

	for define, size in (('WizardImage', 128), ('WizardSmallImage', 48)):
		frame = extract_icon_png (icon, size) if os.path.isfile (icon) else None

		if frame:
			path = os.path.join (os.path.dirname (stage_dir), 'wizard-%d.png' % size)

			with open (path, 'wb') as fn:
				fn.write (frame)

			defines[define] = path

	args = [iscc]
	args += ['/D%s=%s' % (k, v) for k, v in defines.items ()]
	args += ['/O' + out_dir, '/F' + os.path.splitext (os.path.basename (setup_path))[0]]
	args.append (installer)

	try:
		output = run_tool (args)
	finally:
		for define in ('WizardImage', 'WizardSmallImage'):
			if define in defines and os.path.isfile (defines[define]):
				os.remove (defines[define])

	warnings = [l.strip () for l in output.splitlines () if l.lstrip ().lower ().startswith ('warning')]

	for line in warnings:
		warning ('ISCC: ' + line)

	if not os.path.isfile (setup_path):
		raise BuildError ('ISCC did not write "%s"' % setup_path)

	success ('Installer "%s"' % os.path.basename (setup_path))

def sign_files (gpg, paths, local_user=SIGNING_KEY_FINGERPRINT):
	for path in paths:
		sig = path + '.sig'

		# Relative names with the file's folder as working directory: the gpg of Git for Windows is
		# an MSYS build and does not take every Windows path.
		args = [gpg, '--yes', '--no-armor', '--digest-algo', 'SHA512', '--local-user', local_user + '!', '--detach-sign', '--output', os.path.basename (sig), os.path.basename (path)]

		print ('> ' + subprocess.list2cmdline (args))
		sys.stdout.flush ()

		if subprocess.run (args, cwd=os.path.dirname (path)).returncode != 0 or not os.path.isfile (sig):
			raise BuildError ('gpg could not sign "%s"' % os.path.basename (path))

		verified = subprocess.run ([gpg, '--batch', '--status-fd', '1', '--verify', os.path.basename (sig), os.path.basename (path)],
			cwd=os.path.dirname (path), stdout=subprocess.PIPE)
		valid = [line.split () for line in verified.stdout.splitlines () if line.startswith (b'[GNUPG:] VALIDSIG ')]
		if (verified.returncode or len (valid) != 1 or len (valid[0]) < 11 or valid[0][2] != local_user.encode ('ascii')
				or valid[0][6:11] != [b'4', b'0', b'1', b'10', b'00']):
			raise BuildError ('GPG could not verify the release signature of "%s"' % os.path.basename (path))

		success ('Signed "%s"' % os.path.basename (path))

def sign_version (gpg, work_dir, version):
	if not re.fullmatch (r'(?:0|[1-9][0-9]{0,9})(?:\.(?:0|[1-9][0-9]{0,9})){2}', version) or any (int (part) > 0xffffffff for part in version.split ('.')):
		raise BuildError ('Invalid release version: "%s"' % version)

	payload = ('manifest=bwallc-update;\nbwallc=%s;\n' % version).encode ('ascii')
	path = os.path.join (work_dir, 'manifest')
	write_atomic (path, payload)
	sign_files (gpg, [path])
	signature = read_bytes (path + '.sig')

	if read_bytes (path) != payload or not 0 < len (signature) <= 4096:
		raise BuildError ('Invalid signed version file.')

	manifest = os.path.join (work_dir, 'VERSION')
	write_atomic (manifest, payload + signature)
	return manifest

def publish_files (files):
	backups = {}
	published = []
	try:
		for target, source in files.items ():
			if source and (not os.path.isfile (source) or not os.path.getsize (source)):
				raise BuildError ('Missing or empty package file: "%s"' % source)

			if os.path.exists (target):
				fd, backup = tempfile.mkstemp (dir=os.path.dirname (target), prefix=os.path.basename (target) + '.', suffix='.bak')
				os.close (fd)
				backups[target] = backup
				shutil.copy2 (target, backup)

		for target, source in files.items ():
			if source:
				try:
					os.replace (source, target)
				except OSError as error:
					if error.errno != errno.EXDEV:
						raise
					write_atomic (target, read_bytes (source), skip_identical=False)
			elif target in backups:
				os.remove (target)
			else:
				continue
			published.append (target)
	except BaseException:
		for target in reversed (published):
			backup = backups.pop (target, None)
			try:
				if backup:
					os.replace (backup, target)
				else:
					os.remove (target)
			except OSError as error:
				warning ('Cannot restore "%s" (backup: %s): %s' % (target, backup, error))
		raise
	finally:
		for backup in backups.values ():
			try:
				os.remove (backup)
			except OSError as error:
				warning ('Cannot remove "%s": %s' % (backup, error))

def main ():
	args = parse_options (sys.argv[1:], [
		('--name-short', {'required': True}),
		('--version', {'required': True}),
		('--name', {'default': None}),
		('--project-dir', {'default': DEFAULT_PROJECT_DIRECTORY}),
		('--out-dir', {'default': None}),
		('--manual-source', {'default': None}),
		('--sign', {'action': 'store_true'}),
	])

	short = args.name_short
	version = args.version
	name = short if args.name is None else args.name
	root = os.path.abspath (args.project_dir)
	manual = manual_source (root, args.manual_source)

	m = VERSION_PATTERN.match (version)

	if not m:
		raise BuildError ('Version must be X.Y.Z (optionally with a -suffix): "%s"' % version)

	numeric = '%s.%s.%s' % m.group (1, 2, 3)

	gpg = None

	if args.sign:
		gpg = shutil.which ('gpg')

		if not gpg:
			raise BuildError ('gpg was not found on PATH (Git for Windows ships one in usr\\bin, or install Gpg4win)')

	for folder in (root, os.path.join (root, 'bin'), os.path.join (root, PROGRAM_PATH)):
		if not os.path.isdir (folder):
			raise BuildError ('Not found: "%s"' % folder)

	out_dir = os.path.abspath (args.out_dir) if args.out_dir else os.path.join (root, 'dist')
	os.makedirs (out_dir, exist_ok=True)

	stem = '%s-%s' % (short, version)
	title ('Versions')

	check_versions (root, version, os.path.join (root, PROGRAM_PATH, short + '.exe'))

	title ('Manual')

	check_manual_anchors.check (root, manual)

	title ('Licenses')

	notices = third_party_notices (root, short)
	success ('%s, %d bytes' % (notices_name (short), len (notices.encode ('utf-8'))))

	work_dir = tempfile.mkdtemp (prefix=short + '-package-')
	stage_dir = os.path.join (work_dir, short)

	portable_path = os.path.join (work_dir, stem + '-portable.zip')
	setup_path = os.path.join (work_dir, stem + '-setup.exe')
	pdb_path = os.path.join (work_dir, stem + '-pdb.zip')
	hash_path = os.path.join (work_dir, stem + '.sha256')

	try:
		title ('Clean up')

		clean_program (os.path.join (root, PROGRAM_PATH))

		title ('Portable package')

		names = stage_portable (root, short, stage_dir, notices, manual)
		executable = read_bytes (os.path.join (stage_dir, short + '.exe'))
		if any (flag.encode ('utf-16le') in executable for flag in ('RELEASE_CHECK_PORT', 'UPDATECHECK_PIN_RELEASE')) or bytes.fromhex ('8569e3fe630772ea6abb05d523c837e26381aac5') in executable:
			raise BuildError ('Update test build cannot be packaged.')
		make_zip (stage_dir, names, portable_path)
		success ('"%s": %s' % (os.path.basename (portable_path), ', '.join (names)))

		title ('Installer')

		if name:
			build_installer (root, name, short, version, numeric, stage_dir, work_dir, setup_path)
		else:
			warning ('Disabled by command line')

		title ('Debug symbols')

		empty_folder (stage_dir)
		pdb = os.path.join (root, PROGRAM_PATH, short + '.pdb')

		if not os.path.isfile (pdb):
			raise BuildError ('Not found: "%s"' % pdb)

		shutil.copyfile (pdb, os.path.join (stage_dir, short + '.pdb'))
		make_zip (stage_dir, [short + '.pdb'], pdb_path)
		success ('"%s"' % os.path.basename (pdb_path))

		title ('Checksums')

		release_files = [p for p in (portable_path, setup_path) if os.path.isfile (p)]
		lines = ['%s *%s\n' % (sha256_file (p), os.path.basename (p)) for p in release_files]
		write_atomic (hash_path, ''.join (lines).encode ('ascii'), skip_identical=False)
		success ('"%s"' % os.path.basename (hash_path))


		title ('Signatures')

		if gpg:
			if version != numeric or not name or short != 'bwallc':
				raise BuildError ('Signing needs a regular bwallc release with an installer.')
			sign_files (gpg, release_files + [hash_path])
			manifest = sign_version (gpg, work_dir, numeric)
		else:
			print ('not signed; for a release: python scripts\\build_package.py ... --sign')

		files = {}
		for path in (portable_path, setup_path, pdb_path, hash_path):
			target = os.path.join (out_dir, os.path.basename (path))
			files[target] = path if path != setup_path or name else None
			if path != pdb_path:
				files[target + '.sig'] = path + '.sig' if gpg and files[target] else None
		if gpg:
			files[os.path.join (root, 'VERSION')] = manifest
		publish_files (files)
	finally:
		remove_tree (work_dir)

	print ()
	print ('Output: ' + out_dir)

	return 0

if __name__ == '__main__':
	run_main (main)
