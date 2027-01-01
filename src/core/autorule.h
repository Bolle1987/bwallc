// Copyright (c) 2027 Bolle - https://github.com/Bolle1987

#pragma once

#include "lib/routine.h"
#include "core/model.h"

// Automatic rules never become WFP filters themselves: a match only sets the normal flags of the app
// entry, which then gets its usual path filter.
//
// Path pattern syntax:
// - absolute path with a drive letter, environment variables are expanded; no UNC, no "\\?\"
// - "*" stands for 0-n characters inside one segment and never crosses "\"
// - at most one "*" per segment and at most AUTORULE_WILDCARD_SEGMENTS_MAX segments with one,
//   the file name included; the first segment after the drive is always literal
// - the file name ends with a literal ".exe"; no "?", no "**"
// Compare segments ordinally and case-insensitively.

#define AUTORULE_WILDCARD_SEGMENTS_MAX 2
#define AUTORULE_PATTERN_CCH_MAX 2048
#define AUTORULE_STARTSCAN_MAX 256 // the most files a background run takes from one rule's pattern, and the most undecided entries

// the largest rule_id: the lists of the main window mark the rows of path rules with the bit
// above it
#define AUTORULE_ID_MAX 0x7FFFFFFFUL

// a file larger than AUTORULE_HASH_FILESIZE_MAX is never hashed and never matches
#define AUTORULE_HASHES_MAX 64
#define AUTORULE_HASH_CCH 64 // hex digits of a SHA-256
#define AUTORULE_HASH_FILESIZE_MAX (512LL * 1024 * 1024)

// ITEM_APP.autorule_state: the flags an automatic rule left on the entry. A later difference
// means the entry was changed by hand (checkbox, "Disable notifications", trusted mark, timer,
// notification buttons, editor), whatever ui path did it.
#define AUTORULE_STATE_ENABLED 0x01
#define AUTORULE_STATE_SILENT 0x02
#define AUTORULE_STATE_LOCKDOWNALLOWED 0x04

typedef enum ENUM_AUTORULE_PATTERN
{
	AUTORULE_PATTERN_OK = 0,
	AUTORULE_PATTERN_EMPTY,
	AUTORULE_PATTERN_ENVIRONMENT, // unknown variable
	AUTORULE_PATTERN_RELATIVE, // no drive letter, UNC or "\\?\"
	AUTORULE_PATTERN_DOTSEGMENT,
	AUTORULE_PATTERN_INVALIDCHAR, // ":" outside the drive (alternate data stream), control or reserved character
	AUTORULE_PATTERN_TRAILING, // segment ends with a dot or a space
	AUTORULE_PATTERN_EXTENSION, // file name missing or not ending with ".exe"
	AUTORULE_PATTERN_WILDCARD, // "?", "**", two "*" in a segment, too many or misplaced "*" segments
	AUTORULE_PATTERN_TOOLONG,
} ENUM_AUTORULE_PATTERN;

typedef enum ENUM_AUTORULE_STATUS
{
	AUTORULE_STATUS_OK = 0,
	AUTORULE_STATUS_PATTERN,
	AUTORULE_STATUS_PUBLISHER, // the publisher condition is incomplete or damaged
	AUTORULE_STATUS_NOCONDITION,
	AUTORULE_STATUS_FILEWILDCARD, // An allow rule with a filename wildcard needs a signature or hash condition.
	AUTORULE_STATUS_CHECK, // the check type (rules.xml "check") is unknown or does not fit the conditions
	AUTORULE_STATUS_HASH, // check "hash" without a valid list of allowed files (rules.xml "hashes")
	AUTORULE_STATUS_USERWRITABLE, // an allow rule with check "path" in a folder normal users can write to (CFG_AUTO_RULES_WRITABLE_NEEDS_CHECK)
} ENUM_AUTORULE_STATUS;

typedef enum ENUM_AUTORULE_BINDING
{
	AUTORULE_BINDING_PUBLISHER = 0, // subject and the issuing CA or its PCA (AUTORULE_PUBLISHER): survives a new certificate and a new issuing CA
	AUTORULE_BINDING_CERTIFICATE, // the signer's certificate itself
} ENUM_AUTORULE_BINDING;

// A publisher condition as rules.xml keeps it; any string may be NULL. It only ever matches a
// file whose signature WinVerifyTrust accepted, and all values come from that signature.
//
// The binding "publisher" takes a file with the same subject whose issuing CA is the saved one
// (issuer_thumbprint) or, with pca_key, another issuing CA of the same organization (issuer_org)
// that the same PCA key certified. The PCA is the certificate that issued the issuing CA, and only
// when it is not the root of the chain: a cloud signing service may switch between
// several issuing CAs below one PCA from build to build, while a root may have issuing CAs
// of other operators directly below it. The key instead of the certificate, because the same PCA
// comes as a cross-signed and as a self-signed certificate depending on the chain windows builds.
typedef struct AUTORULE_PUBLISHER
{
	PR_STRING subject; // "CN=..., O=..., C=..." of the signer (verify_file_forrule)
	PR_STRING binding; // "publisher" (also when missing) or "certificate"
	PR_STRING issuer_name; // shown only
	PR_STRING issuer_thumbprint; // SHA-256 of the issuing CA's certificate, hex
	PR_STRING issuer_org; // O= of the issuing CA's subject, required with pca_key
	PR_STRING pca_key; // SHA-256 of the PCA's SubjectPublicKeyInfo, hex; NULL when the issuing CA's issuer is the root
	PR_STRING pca_name; // shown only
	PR_STRING signer_thumbprint; // SHA-256 of the signer's certificate, hex
	PR_STRING original_filename; // "File name" of "How narrow?": OriginalFilename of the signed version resource
	PR_STRING product_name; // "Product name" of "How narrow?": ProductName of the signed version resource
	PR_STRING version_min; // "a.b.c.d", the file version must not be lower
	// How the file is checked ("Check additionally" in the editor): "path" (the pattern only),
	// "signature" (the publisher condition) or "hash" (the list in hashes); missing = "signature"
	// with a publisher condition, "hash" with hashes, else "path". An unknown value and one that
	// does not fit the other values (publisher values with "hash", hashes with anything else) make
	// the rule never apply (AUTORULE_STATUS_CHECK); it is saved as it was loaded.
	PR_STRING check;
	// The allowed files of check "hash": "<SHA-256>:<file name>:<version>" joined by "|" (neither
	// character can be part of a file name); name and version are shown only and may be empty. A
	// missing, empty or damaged list makes the rule never apply (AUTORULE_STATUS_HASH); it is saved
	// as it was loaded.
	PR_STRING hashes;
	// the reference file the values came from (with the variable of its folder in front, as the
	// pattern), for the editor only: never part of the check, a missing or damaged one changes
	// nothing. A newer file the rule decided with the same values takes its place
	// (autorule_onappadded).
	PR_STRING reference;
} AUTORULE_PUBLISHER, *PAUTORULE_PUBLISHER;

typedef struct AUTORULE_SIGNATURE
{
	PR_STRING subject;
	PR_STRING issuer_name;
	PR_STRING signer_thumbprint;
	PR_STRING issuer_thumbprint;
	PR_STRING issuer_org;
	PR_STRING pca_key; // as AUTORULE_PUBLISHER, NULL in a chain of three or fewer certificates or without issuer_org
	PR_STRING pca_name;
	PR_STRING original_filename;
	PR_STRING internal_name;
	PR_STRING product_name;
	PR_STRING file_hash; // SHA-256 of the file, read through the handle the signature was checked on
	ULONG64 file_version; // VS_FIXEDFILEINFO, valid with is_versioninfo
	LONG status; // ERROR_SUCCESS only when WinVerifyTrust accepted the whole chain
	ULONG elapsed_ms;
	BOOLEAN is_checked;
	BOOLEAN is_catalog;
	BOOLEAN is_versioninfo;
	BOOLEAN is_placechecked; // is_protectedplace was looked at (rules with a publisher alone)
	BOOLEAN is_protectedplace;
	// The hash condition (autorule_checkhash), independent of the signature fields above: the
	// SHA-256 of the whole file, NULL when it could not be read or is larger than
	// AUTORULE_HASH_FILESIZE_MAX (hash_status).
	PR_STRING content_hash;
	LONG hash_status; // NTSTATUS
	ULONG hash_elapsed_ms;
	BOOLEAN is_hashchecked;
} AUTORULE_SIGNATURE, *PAUTORULE_SIGNATURE;

typedef struct AUTORULE_HASHENTRY
{
	PR_STRING hash; // AUTORULE_HASH_CCH hex digits, upper case
	PR_STRING file_name; // shown only, NULL when empty
	PR_STRING file_version; // shown only, NULL when empty
} AUTORULE_HASHENTRY, *PAUTORULE_HASHENTRY;

// Kept in g_autorules_list (lock_autorules, see core/state.h). An entry is never changed once it
// is in the list; a change replaces the object, so a referenced snapshot stays consistent
// without holding the lock.
typedef struct ITEM_AUTORULE
{
	PR_STRING name;
	PR_STRING comment;

	PR_STRING path_pattern; // as saved, with environment variables
	PR_STRING path_pattern_exp; // normalized; NULL while the pattern is missing or invalid

	AUTORULE_PUBLISHER publisher; // as saved, also when invalid

	PR_ARRAY hash_entries; // AUTORULE_HASHENTRY parsed from publisher.hashes, NULL unless valid

	LONG64 timestamp; // created

	ULONG64 version_min; // parsed from publisher.version_min, 0 = none

	ULONG rule_id; // stable, independent of the name
	ULONG wildcard_count;

	ENUM_AUTORULE_PATTERN pattern_status;
	ENUM_AUTORULE_STATUS rule_status; // only AUTORULE_STATUS_OK ever decides an entry
	ENUM_AUTORULE_BINDING binding;

	struct
	{
		ULONG is_enabled : 1;
		ULONG is_block : 1;
		ULONG is_lockdownallowed : 1; // Mark apps allowed by this rule as trusted.
		ULONG is_userwritable : 1; // normal users can create files where the pattern points, checked when created
		ULONG is_filewildcard : 1; // "*" in the file name
		ULONG is_publisher : 1; // has a publisher condition (valid or not, see rule_status)
		ULONG is_hash : 1; // check "hash": the file has to be one of hash_entries (valid or not, see rule_status)
		ULONG spare_bits : 25;
	} DUMMYSTRUCTNAME;
} ITEM_AUTORULE, *PITEM_AUTORULE;

FORCEINLINE BOOLEAN autorule_needshashrepair (
	_In_ PITEM_AUTORULE ptr_rule
)
{
	return ptr_rule->is_hash && !ptr_rule->hash_entries;
}

typedef struct AUTORULE_MATCH
{
	PITEM_AUTORULE rule; // deciding rule, referenced; NULL = no rule matched
	PITEM_AUTORULE conflict; // allow rule that lost against a block rule, referenced
	PR_STRING file_hash; // SHA-256 of the file when the deciding rule checked its signature or hash, referenced
	BOOLEAN is_samevalues; // the deciding rule has a signature check and the file gave the values it saved (autorule_issamesignaturevalues)
} AUTORULE_MATCH, *PAUTORULE_MATCH;

typedef enum ENUM_AUTORULE_TRIGGER
{
	AUTORULE_TRIGGER_CONNECT, // first blocked attempt of a new app (log worker)
	AUTORULE_TRIGGER_STARTUP, // startup scan (checked on g_file_queue, applied on the ui thread)
	AUTORULE_TRIGGER_APPLY, // a rule saved in its editor, applied to the files it found (as startup)
} ENUM_AUTORULE_TRIGGER;

typedef struct AUTORULE_NOTICE
{
	PR_ARRAY items;
} AUTORULE_NOTICE, *PAUTORULE_NOTICE;

LPCWSTR autorule_getpatternstatusname (
	_In_ ENUM_AUTORULE_PATTERN status
);

// Expands the environment variables of a pattern or path. The system folders (%ProgramFiles%,
// %ProgramFiles(x86)%, %SystemRoot%, %windir%, %ProgramData% and a few more) come from the
// system configuration, never from the process environment; any other variable (%LOCALAPPDATA%,
// %TEMP%) from the environment, an unknown one stays as written. FALSE when a system folder
// cannot be read.
_Success_ (return)
BOOLEAN autorule_expandvariables (
	_In_ PR_STRINGREF string,
	_Outptr_ PR_STRING_PTR out_buffer
);

// out_buffer is set only for AUTORULE_PATTERN_OK; no 8.3 or reparse point resolution here
ENUM_AUTORULE_PATTERN autorule_normalizepattern (
	_In_ PR_STRINGREF pattern,
	_Outptr_result_maybenull_ PR_STRING_PTR out_buffer,
	_Out_opt_ PULONG out_wildcards
);

// pattern: the output of autorule_normalizepattern; path: a canonical dos path
// ("X:\..."), anything else never matches
BOOLEAN autorule_matchpath (
	_In_ PR_STRINGREF pattern,
	_In_ PR_STRINGREF path
);

// A new, unlisted rule; the pattern is normalized and the publisher condition checked here. An
// invalid pattern or condition is kept as it is (saved again unchanged), but the rule never
// applies (rule_status). The strings of publisher are referenced.
PITEM_AUTORULE autorule_create (
	_In_opt_ PR_STRING name,
	_In_opt_ PR_STRING comment,
	_In_opt_ PR_STRING path_pattern,
	_In_opt_ PAUTORULE_PUBLISHER publisher,
	_In_ ULONG rule_id,
	_In_ LONG64 timestamp,
	_In_ BOOLEAN is_enabled,
	_In_ BOOLEAN is_block,
	_In_ BOOLEAN is_lockdownallowed
);

// Reference the nonempty strings. Return TRUE if at least one publisher field was present.
// Check type, hashes, and the reference path do not affect the result.
BOOLEAN autorule_copypublisher (
	_Out_ PAUTORULE_PUBLISHER destination,
	_In_ PAUTORULE_PUBLISHER source
);

VOID autorule_deletepublisher (
	_Inout_ PAUTORULE_PUBLISHER publisher
);

// dereferences the strings of a signature check and of a hash check, the other fields stay
VOID autorule_deletesignature (
	_Inout_ PAUTORULE_SIGNATURE signature
);

// hashes in upper case, freed with r_obj_dereference; FALSE, and no array, for an invalid list
_Success_ (return)
BOOLEAN autorule_parsehashes (
	_In_ PR_STRINGREF string,
	_Outptr_opt_ PR_ARRAY_PTR out_entries
);

_Ret_maybenull_
PR_STRING autorule_formathashes (
	_In_ PR_ARRAY entries
);

PR_ARRAY autorule_createhashes ();

// the strings referenced at the end of the list; FALSE when the hash is in it already
BOOLEAN autorule_addhash (
	_Inout_ PR_ARRAY entries,
	_In_ PR_STRING hash,
	_In_opt_ PR_STRING file_name,
	_In_opt_ PR_STRING file_version
);

// the index of a hash in the list (either case), SIZE_MAX when it is not there
ULONG_PTR autorule_findhash (
	_In_ PR_ARRAY entries,
	_In_ PR_STRINGREF hash
);

VOID autorule_checkhash (
	_In_ PR_STRINGREF path,
	_Inout_ PAUTORULE_SIGNATURE signature
);

// "a.b.c.d" (one to four numbers up to 65535) to the 64-bit file version
_Success_ (return)
BOOLEAN autorule_parseversion (
	_In_ PR_STRINGREF string,
	_Out_ PULONG64 version
);

PR_STRING autorule_formatversion (
	_In_ ULONG64 version
);

_Ret_maybenull_
PR_STRING autorule_getsubjectname (
	_In_opt_ PR_STRING subject
);

// Whether the rule decides the file at path: its path pattern and, with a publisher condition,
// the signature (checked into signature on first use, so several rules check a file only once),
// the protected place (autorule_isprotectedplace) for a rule with a publisher alone and the list
// of tools no rule without their name takes; with check "hash" the SHA-256 of the file (hashed
// into signature on first use, the same way). Does not look at is_enabled. No lock may be held by
// the caller.
BOOLEAN autorule_matchfile (
	_In_ PITEM_AUTORULE ptr_rule,
	_In_ PR_STRINGREF path,
	_Inout_ PAUTORULE_SIGNATURE signature
);

// Below the Program Files folders or the store's folder as HKLM names them, and from that folder
// down to the file owned by SYSTEM, Administrators or TrustedInstaller and not changeable for a
// normal program of this user (where an allow rule with a publisher alone applies). Any check that
// cannot be made means FALSE.
BOOLEAN autorule_isprotectedplace (
	_In_ PR_STRINGREF path
);

// the file (by its name or the signed OriginalFilename or InternalName of signature) is a tool an
// allow rule with a publisher only takes when it names the tool itself; with
// is_interpreterblocked (a rule that names no file) an interpreter as well. The name of the tool
// goes to tool_name.
_Success_ (return)
BOOLEAN autorule_isblockedtool (
	_In_ PR_STRINGREF path,
	_In_opt_ PAUTORULE_SIGNATURE signature,
	_In_ BOOLEAN is_interpreterblocked,
	_Out_writes_opt_ (tool_name_length) LPWSTR tool_name,
	_In_ ULONG tool_name_length
);

BOOLEAN autorule_isinterpreter (
	_In_ PR_STRINGREF name
);

// adds a reference of the rule to g_autorules_list; a missing, taken or too large rule_id
// (above AUTORULE_ID_MAX) is replaced by a free one
VOID autorule_add (
	_In_ PITEM_AUTORULE ptr_rule
);

VOID autorule_clear ();

// referenced copy of g_autorules_list, to be used without the lock
PR_LIST autorule_getsnapshot ();

_Ret_maybenull_
PITEM_AUTORULE autorule_getbyid (
	_In_ ULONG rule_id
);

// Which rule decides an app entry: only enabled rules with rule_status AUTORULE_STATUS_OK, only
// regular apps (no services, uwp, system, svchost or bwall classic itself). The signature is checked at
// most once, and only when a rule with a publisher condition is still in question; that can take
// a while (10-500 ms, longer with an online revocation check). The hash of a hash rule the same way
// (seconds for a large file). A block rule wins; among rules of
// the same action the more specific one (autorule_compare). Does not look at the entry's own
// flags, the caller decides whether the entry is still undecided. No lock may be held by the
// caller.
BOOLEAN autorule_evaluate (
	_In_ PITEM_APP ptr_app,
	_Out_ PAUTORULE_MATCH match
);

VOID autorule_deletematch (
	_Inout_ PAUTORULE_MATCH match
);

// sets the decision on an entry that is not yet in g_apps_table (rulesfile_addapplication_ex),
// so no other thread ever sees it undecided
VOID autorule_setdecision (
	_Inout_ PITEM_APP ptr_app,
	_In_ PAUTORULE_MATCH match
);

// after an entry was decided by a rule: error log line, a balloon when a block rule won over
// an allow rule and, for an entry allowed on its first attempt or by a saved rule, its filter
// (debounced, through the trial session while the remote lockout guard runs). With the option
// IsNotificationsAutoRules the decision is told in the notification area as well: at once
// without a notice, otherwise collected for autorule_flushnotice. On a first attempt or at the
// startup scan, a rule with a signature check whose values the file gave (match->is_samevalues)
// takes the file as its reference, unless the reference it has is still there and not older; the
// caller saves the rules file.
VOID autorule_onappadded (
	_In_ PITEM_APP ptr_app,
	_In_ PAUTORULE_MATCH match,
	_In_ ENUM_AUTORULE_TRIGGER trigger,
	_Inout_opt_ PAUTORULE_NOTICE notice
);

BOOLEAN autorule_isnoticeenabled ();

VOID autorule_initnotice (
	_Out_ PAUTORULE_NOTICE notice
);

VOID autorule_flushnotice (
	_Inout_ PAUTORULE_NOTICE notice
);

VOID autorule_deletenotice (
	_Inout_ PAUTORULE_NOTICE notice
);

VOID autorule_setstate (
	_Inout_ PITEM_APP ptr_app
);

// A rule decided the entry, but it was changed by hand since: other flags than the rule left,
// a timer, or a user rule of its own. Such an entry counts as decided by hand: rules.xml
// gets "autorule_override" (with the rule's id) instead of "autorule", the source text says
// so and no rule decides it again; loaded that way, is_autoruleoverride is set.
// apps_with_rules: the snapshot of rulesfile_createappswithrules, required while lock_apps is held
// (lock_rules must not be taken inside it); NULL asks lock_rules itself.
BOOLEAN autorule_isoverridden (
	_In_ PITEM_APP ptr_app,
	_In_opt_ PR_HASHTABLE apps_with_rules
);

// Whether a new app looks like a new version of an allowed entry: the same number of folders and
// the same file name, exactly one folder different (not the drive, not the first folder after it).
// Returns the pattern for both, the different folder up to its first digit with "*"
// ("app-1.0.9016" to "app-*"), otherwise "*"; NULL when the paths do not look like that. Works on
// paths with variables in front as well (%LOCALAPPDATA%\...), they have to be the same in both.
_Ret_maybenull_
PR_STRING autorule_getversionpattern (
	_In_ PR_STRINGREF new_path,
	_In_ PR_STRINGREF old_path
);

// The pattern widened so it also takes path: both have the same number of segments and exactly one
// folder of the pattern does not take the one of path (not the drive or the variable in front, not
// the first folder after it, not the file name); that folder becomes the folder of path up to its
// first digit with "*" ("app-1.0.9016" to "app-*") when the pattern's folder starts the same way,
// otherwise "*". Both in the same form, with variables in front or expanded. NULL when the pattern
// takes path already or cannot be widened that way. The result is not checked as a pattern.
_Ret_maybenull_
PR_STRING autorule_extendpattern (
	_In_ PR_STRINGREF pattern,
	_In_ PR_STRINGREF path
);

// The pattern of the rule widened to take the file at path (autorule_extendpattern), with the
// variables of the rule's pattern where both start the same way, else expanded; NULL when the rule
// has no pattern, its pattern takes path already, or the widened one would not be valid.
_Ret_maybenull_
PR_STRING autorule_getextendedpattern (
	_In_ PITEM_AUTORULE ptr_rule,
	_In_ PR_STRING path
);

// A path with the environment variable of its longest known folder in front
// (%LOCALAPPDATA%\Vendor\app-1.0.9016\Vendor.exe), so a rule works on other machines as well;
// the drive alone is left as it is. The folders are compared in their long form, as the image
// path of a process has them.
PR_STRING autorule_unexpandpath (
	_In_ PR_STRING path
);

// The CA the binding "publisher" is bound to, as the editor shows it: the PCA when the condition
// has one, else the issuing CA. Not referenced, NULL without a name.
_Ret_maybenull_
PR_STRING autorule_getanchorname (
	_In_ PAUTORULE_PUBLISHER publisher
);

// The editor detects duplicates by action, normalized pattern, check type, and the compared
// signature or hash fields. It ignores enable state, trusted status, reference path, and certificate
// identifiers. The runtime matcher can distinguish certificates that this comparison treats as equal.
BOOLEAN autorule_issamerule (
	_In_ PITEM_AUTORULE rule1,
	_In_ PITEM_AUTORULE rule2
);

// another listed rule for which autorule_issamerule holds, referenced; exclude_id: the rule being
// edited (0 = none)
_Ret_maybenull_
PITEM_AUTORULE autorule_findsamerule (
	_In_ PITEM_AUTORULE ptr_rule,
	_In_ ULONG exclude_id
);

// The validly signed file gives the values the rule's signature check saved: the subject, with
// the binding "publisher" the issuing CA or another one below the same PCA (AUTORULE_PUBLISHER),
// with "certificate" the signer, and the steps "File name" and "Product name" where the rule has
// them. The file version is not compared, the rule takes it "and higher".
BOOLEAN autorule_issamesignaturevalues (
	_In_ PITEM_AUTORULE ptr_rule,
	_In_ PAUTORULE_SIGNATURE signature
);

// The validly signed file comes from the rule's publisher (same subject) and is no older than its
// minimum version, but gives other values than the rule saved (an issuing CA the binding does not
// take, a new certificate, another file or product name): the rule can take it with the file as
// its new reference.
BOOLEAN autorule_isupdatablesignature (
	_In_ PITEM_AUTORULE ptr_rule,
	_In_ PAUTORULE_SIGNATURE signature
);

BOOLEAN autorule_isnewversionenabled ();

// A new entry no rule decided (log worker, before it is published). An allowed rule whose pattern
// takes the path already gets no second one: with a signature check whose values the new file
// does not give (autorule_isupdatablesignature) or a hash list it is not in, its alert suggests
// that rule with the new file (ptr_app->newversion_rule, is_newversionfile), otherwise nothing.
// Otherwise, when the entry looks like a new version of an allowed entry
// (autorule_getversionpattern) that a rule allowed or whose path a rule's pattern takes, the alert
// suggests that rule widened to the new path (autorule_getextendedpattern), with the new file when
// the rule's check needs it. Without such a rule the alert suggests a new rule for all versions
// (ptr_app->newversion_hash): both files validly signed by the same publisher, so that the binding
// "publisher" of the new file takes the old one, with a publisher condition
// (is_newversionpublisher), otherwise only in a folder normal users cannot write to,
// since the pattern alone would let anything in there. Checks signatures or hashes, so it can take
// a while; no lock may be held by the caller.
VOID autorule_findnewversion (
	_Inout_ PITEM_APP ptr_app
);

// the entry was allowed by a rule and is still allowed: no notification for its blocked
// attempts (the first ones were blocked before its filter existed)
BOOLEAN autorule_isnotifysuppressed (
	_In_ PITEM_APP ptr_app
);

typedef struct AUTORULE_DECISION
{
	PR_STRING path; // referenced
	AUTORULE_MATCH match;
} AUTORULE_DECISION, *PAUTORULE_DECISION;

// The signature checks of the startup scan and of a saved rule run on g_file_queue, never on the
// ui thread. The job collects the decisions and hands them to the main window
// (WM_AUTORULE_DECIDED, autoruleui_ondecided), which applies them: the entries' rows and
// notifications belong to it.
typedef struct AUTORULE_JOB
{
	PITEM_AUTORULE rule; // AUTORULE_TRIGGER_APPLY: the saved rule, referenced
	PR_ARRAY decisions; // AUTORULE_DECISION
	AUTORULE_NOTICE notice; // one notice for the whole run
	ULONG_PTR next; // the first decision not applied yet (applied in parts, see autoruleui_ondecided)
	ULONG decided;
	ENUM_AUTORULE_TRIGGER trigger;
	BOOLEAN is_trusted;
	BOOLEAN is_asked;
} AUTORULE_JOB, *PAUTORULE_JOB;

// ui thread, on startup after the rules file was loaded, or later when it waited for the filters
// (filtersoff.h): queues the scan that decides undecided entries and adds the files the patterns
// find on disk. The signatures are checked on g_file_queue, the decisions are applied by
// autoruleui_ondecided.
VOID autorule_startupscan (
	VOID
);

// ui thread, after a rule was saved: queues the check of the files it matches that have no
// decision yet (with a publisher condition or a hash only those whose signature or hash fits);
// autoruleui_ondecided shows them before it applies the rule to them
VOID autorule_queueapply (
	_In_ PITEM_AUTORULE ptr_rule
);

// ui thread: the next decisions of a job (a chunk, so the window stays responsive with many) for
// the files that are still open, entries added as needed; counted in job->decided, job->next
// says whether any are left
VOID autorule_applydecisions (
	_Inout_ PAUTORULE_JOB job
);

VOID autorule_deletejob (
	_In_ PAUTORULE_JOB job
);

// The rule a decision of a background run was made with is still in the list as it was and still
// switched on; a copy that differs only in its reference file counts as the same (a decision moves
// it, autorule_onappadded). Switching a rule on or off, editing or deleting it replaces or removes
// the listed object, so a decision made before that is not applied; the next start or first
// attempt decides.
BOOLEAN autorule_iscurrentrule (
	_In_ PITEM_AUTORULE ptr_rule
);

// the files on disk the pattern of a rule finds, whether the rule is enabled or not, at most
// AUTORULE_STARTSCAN_MAX (is_capped then); the paths are added to files referenced
VOID autorule_findfiles (
	_In_ PITEM_AUTORULE ptr_rule,
	_Inout_ PR_LIST files,
	_Out_opt_ PBOOLEAN is_capped
);

// a file a rule may still decide: no entry yet, or a regular one of this path still undecided; an
// entry of another path under the same hash closes the file
BOOLEAN autorule_isopenfile (
	_In_ PR_STRING path
);

// "Matches" of the list: the regular app entries whose path the pattern of the rule matches; for
// a rule with a publisher condition or a hash, which the list cannot check, the entries it decided
ULONG autorule_countapps (
	_In_ PITEM_AUTORULE ptr_rule
);

// the entries the rule decided and that were not changed by hand since
VOID autorule_getruleapps (
	_In_ ULONG rule_id,
	_Inout_ PR_ARRAY app_hashes
);

VOID autorule_replace (
	_In_ PITEM_AUTORULE ptr_rule
);

VOID autorule_remove (
	_In_ ULONG rule_id
);

// a new object with the same rule, switched on or off (a listed rule is never changed)
PITEM_AUTORULE autorule_createcopy (
	_In_ PITEM_AUTORULE ptr_rule,
	_In_ BOOLEAN is_enabled
);

BOOLEAN autorule_iswritablecheckrequired ();

// ui thread, after CFG_AUTO_RULES_WRITABLE_NEEDS_CHECK changed: every listed rule whose rule_status the
// option changes is replaced by a new object with the same values (a listed rule is never changed);
// TRUE when one was, the caller refreshes the list "Path rules" and its count. Entries decided
// before stay as they are; decisions of a background run for a replaced rule are dropped
// (autorule_iscurrentrule).
BOOLEAN autorule_refreshstatus (
	VOID
);

_Ret_maybenull_
PR_STRING autorule_getsourcetext (
	_In_ PITEM_APP ptr_app
);

// hidden, test-only entry point (-selftest-signature <file> [-selftest-revocation]) for the sandbox
// tests: the signature check of the publisher conditions for one file, written as key=value lines
// to "<data dir>\selftest-signature.txt"; TRUE when the file was written
BOOLEAN autorule_selftest_signature ();
