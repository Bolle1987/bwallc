// rtypes.h
// project sdk library
//
// Copyright (c) 2019-2025 Henry++

#pragma once

#include <mscat.h>

typedef PSYSTEM_PROCESS_INFORMATION *PSYSTEM_PROCESS_INFORMATION_PTR;
typedef PSECURITY_DESCRIPTOR *PSECURITY_DESCRIPTOR_PTR;
typedef HIMAGELIST *HIMAGELIST_PTR;
typedef HCATADMIN *HCATADMIN_PTR;
typedef HBITMAP *HBITMAP_PTR;
typedef PVOID *PVOID_PTR;
typedef PBYTE *PBYTE_PTR;
typedef HICON *HICON_PTR;
typedef PACL *PACL_PTR;

typedef COMDLG_FILTERSPEC *LPCOMDLG_FILTERSPEC;
typedef TASKDIALOGCONFIG *LPTASKDIALOGCONFIG;
typedef IRegisteredTask *IRegisteredTaskPtr;

#if defined(_ARM64_)
typedef int64x2_t R_INT128;
#else
typedef __m128i R_INT128;
#endif

// VerQueryValue
typedef BOOL (WINAPI *VQV) (
	_In_ LPCVOID pBlock,
	_In_ LPCWSTR lpSubBlock,
	_Outptr_ PVOID_PTR lplpBuffer,
	_Out_ PUINT puLen
	);

// I_QueryTagInformation
typedef ULONG (NTAPI *IQTI) (
	_In_opt_ PCWSTR MachineName,
	_In_ TAG_INFO_LEVEL InfoLevel,
	_Inout_ PTAG_INFO_NAME_FROM_TAG TagInfo
	);

// NtQueryWnfStateData
typedef NTSTATUS (NTAPI *NTQWNFSD) (
	_In_ PCWNF_STATE_NAME StateName,
	_In_opt_ PCWNF_TYPE_ID TypeId,
	_In_opt_ const VOID *ExplicitScope,
	_Out_ PWNF_CHANGE_STAMP ChangeStamp,
	_Out_writes_bytes_to_opt_ (*BufferSize, *BufferSize) PVOID Buffer,
	_Inout_ PULONG BufferSize
	);

// RtlDelayExecution (win10+)
typedef NTSTATUS (NTAPI* RDE)(
	_In_ BOOLEAN Alertable,
	_In_opt_ PLARGE_INTEGER DelayInterval
	);

// GetDpiForSystem (win10rs1+)
typedef UINT (WINAPI *GDFS)(
	VOID
	);

// GetDpiForWindow (win10rs1+)
typedef UINT (WINAPI *GDFW)(
	_In_ HWND hwnd
	);

// GetSystemMetricsForDpi (win10rs1+)
typedef INT (WINAPI *GSMFD)(
	_In_ INT nIndex,
	_In_ UINT dpi
	);

// SystemParametersInfoForDpi (win10rs1+)
typedef BOOL (WINAPI *SPIFP)(
	_In_ UINT uiAction,
	_In_ UINT uiParam,
	_Pre_maybenull_ _Post_valid_ PVOID pvParam,
	_In_ UINT fWinIni,
	_In_ UINT dpi
	);

// RtlDosLongPathNameToNtPathName_I_WithStatus (win10rs1+)
typedef NTSTATUS (NTAPI *RDLPN2NPN)(
	_In_ LPCWSTR DosFileName,
	_Out_ PUNICODE_STRING NtFileName,
	_Out_opt_ LPWSTR *FilePart,
	_Out_opt_ PRTL_RELATIVE_NAME_U RelativeName
	);

// OpenThemeDataForDpi (win10rs2+)
typedef HTHEME (WINAPI *OTDFD)(
	_In_opt_ HWND hwnd,
	_In_ LPCWSTR pszClassList,
	_In_ UINT dpi
	);

// FlushMenuThemes (win10rs5+)
typedef VOID (WINAPI* FMT)();

// SetPreferredAppMode (win10rs5+)
typedef BOOL (WINAPI* SPAM)(
	_In_ PreferredAppMode AppMode
	);

// RefreshImmersiveColorPolicyState (win10rs5+)
typedef VOID (WINAPI* RICPS)();

// GetIsImmersiveColorUsingHighContrast (win10rs5+)
typedef BOOL (WINAPI* GIICUHC)(
	_In_ IMMERSIVE_HC_CACHE_MODE Mode
	);

#define PR_LONG "ld"
#define PR_LONG64 "lld"

#define PR_ULONG "lu"
#define PR_ULONG64 "llu"

#define PR_LONG_PTR PR_LONG64
#define PR_ULONG_PTR PR_ULONG64

#define PR_DEVICE_COUNT 26
#define PR_DEVICE_PREFIX_LENGTH 64

#define PR_SIZE_TREEINDENT 12
#define PR_SIZE_ITEMHEIGHT 20

#define PR_SIZE_BUFFER_OVERFLOW (256 * 1024 * 1024)
#define PR_SIZE_BUFFER 0x8000
#define PR_SIZE_DOWNLOAD_MAX (64 * 1024 * 1024)
#define PR_SIZE_CONCAT_LENGTH_CACHE 16

// safety margin for control text queries whose message takes no buffer size
#define PR_SIZE_TEXT_MARGIN 64
#define PR_SIZE_MAX_STRING_LENGTH (LONG_MAX - 1)

#if defined(__clang__)
#define FALLTHROUGH [[clang::fallthrough]]
#else
#define FALLTHROUGH __fallthrough
#endif

#define I_DEFAULT -8

typedef struct R_GDIPSTARTUPINPUT
{
	UINT32 GdiplusVersion;
	PVOID DebugEventCallback;
	BOOL SuppressBackgroundThread;
	BOOL SuppressExternalCodecs;
} R_GDIPSTARTUPINPUT;

typedef INT (WINAPI *GDIPSTARTUP) (ULONG_PTR*, const R_GDIPSTARTUPINPUT*, PVOID);
typedef INT (WINAPI *GDIPCREATEFROMHDC) (HDC, PVOID*);
typedef INT (WINAPI *GDIPDELETEGRAPHICS) (PVOID);
typedef INT (WINAPI *GDIPSETSMOOTHINGMODE) (PVOID, INT);
typedef INT (WINAPI *GDIPSETPIXELOFFSETMODE) (PVOID, INT);
typedef INT (WINAPI *GDIPCREATEPATH) (INT, PVOID*);
typedef INT (WINAPI *GDIPDELETEPATH) (PVOID);
typedef INT (WINAPI *GDIPADDPATHARC) (PVOID, FLOAT, FLOAT, FLOAT, FLOAT, FLOAT, FLOAT);
typedef INT (WINAPI *GDIPADDPATHRECTANGLE) (PVOID, FLOAT, FLOAT, FLOAT, FLOAT);
typedef INT (WINAPI *GDIPCLOSEPATHFIGURE) (PVOID);
typedef INT (WINAPI *GDIPCREATESOLIDFILL) (ULONG, PVOID*);
typedef INT (WINAPI *GDIPDELETEBRUSH) (PVOID);
typedef INT (WINAPI *GDIPFILLPATH) (PVOID, PVOID, PVOID);
typedef INT (WINAPI *GDIPCREATEPEN1) (ULONG, FLOAT, INT, PVOID*);
typedef INT (WINAPI *GDIPDELETEPEN) (PVOID);
typedef INT (WINAPI *GDIPDRAWPATH) (PVOID, PVOID, PVOID);
typedef INT (WINAPI *GDIPADDPATHELLIPSE) (PVOID, FLOAT, FLOAT, FLOAT, FLOAT);
typedef INT (WINAPI *GDIPDRAWLINES) (PVOID, PVOID, const FLOAT*, INT);
typedef INT (WINAPI *GDIPSETPENLINECAP197819) (PVOID, INT, INT, INT);
typedef INT (WINAPI *GDIPSETPENLINEJOIN) (PVOID, INT);
typedef INT (WINAPI *GDIPCREATEBITMAPFROMSCAN0) (INT, INT, INT, INT, PBYTE, PVOID*);
typedef INT (WINAPI *GDIPGETIMAGEGRAPHICSCONTEXT) (PVOID, PVOID*);
typedef INT (WINAPI *GDIPDISPOSEIMAGE) (PVOID);

typedef struct _R_GDIP
{
	GDIPCREATEFROMHDC CreateFromHDC;
	GDIPDELETEGRAPHICS DeleteGraphics;
	GDIPSETSMOOTHINGMODE SetSmoothingMode;
	GDIPSETPIXELOFFSETMODE SetPixelOffsetMode;
	GDIPCREATEPATH CreatePath;
	GDIPDELETEPATH DeletePath;
	GDIPADDPATHARC AddPathArc;
	GDIPADDPATHRECTANGLE AddPathRectangle;
	GDIPCLOSEPATHFIGURE ClosePathFigure;
	GDIPCREATESOLIDFILL CreateSolidFill;
	GDIPDELETEBRUSH DelBrush;
	GDIPFILLPATH FillPath;
	GDIPCREATEPEN1 CreatePen1;
	GDIPDELETEPEN DelPen;
	GDIPDRAWPATH DrawPath;
	GDIPADDPATHELLIPSE AddPathEllipse;
	GDIPDRAWLINES DrawLines;
	GDIPSETPENLINECAP197819 SetPenLineCap;
	GDIPSETPENLINEJOIN SetPenLineJoin;
	GDIPCREATEBITMAPFROMSCAN0 CreateBitmapFromScan0;
	GDIPGETIMAGEGRAPHICSCONTEXT GetImageGraphicsContext;
	GDIPDISPOSEIMAGE DisposeImage;
	BOOLEAN is_ready;
} R_GDIP, *PR_GDIP;

typedef enum R_LOG_LEVEL
{
	LOG_LEVEL_DISABLED = 0,
	LOG_LEVEL_DEBUG = 1,
	LOG_LEVEL_INFO = 2,
	LOG_LEVEL_WARNING = 3,
	LOG_LEVEL_ERROR = 4,
	LOG_LEVEL_CRITICAL = 5,
} R_LOG_LEVEL, *PR_LOG_LEVEL;

typedef enum R_ERROR_TYPE
{
	ET_NONE = -1,
	ET_WINDOWS = 0,
	ET_NATIVE = 1,
	ET_WINHTTP = 2,
} R_ERROR_TYPE, *PR_ERROR_TYPE;

typedef RTL_RUN_ONCE R_INITONCE;
typedef PRTL_RUN_ONCE PR_INITONCE;

#define PR_INITONCE_INIT RTL_RUN_ONCE_INIT

typedef struct R_FREE_LIST
{
	SLIST_HEADER list_head;

	ULONG_PTR size;

	ULONG maximum_count;
	ULONG count;
} R_FREE_LIST, *PR_FREE_LIST;

typedef struct R_FREE_LIST_ENTRY
{
	SLIST_ENTRY list_entry;
	QUAD_PTR body;
} R_FREE_LIST_ENTRY, *PR_FREE_LIST_ENTRY;

C_ASSERT (FIELD_OFFSET (R_FREE_LIST_ENTRY, list_entry) == 0x00);
C_ASSERT (FIELD_OFFSET (R_FREE_LIST_ENTRY, body) == 0x10);

typedef struct R_QUEUED_LOCK
{
	ULONG_PTR value;
} R_QUEUED_LOCK, *PR_QUEUED_LOCK;

typedef struct DECLSPEC_ALIGN (16) R_QUEUED_WAIT_BLOCK
{
	// A pointer to the next wait block, i.e. the wait block pushed onto the list before this one.
	struct R_QUEUED_WAIT_BLOCK *next_block;

	// A pointer to the previous wait block, i.e. the wait block pushed onto the list after this one.
	struct R_QUEUED_WAIT_BLOCK *previous_block;

	// A pointer to the last wait block, i.e. the first waiter pushed onto the list.
	struct R_QUEUED_WAIT_BLOCK *last_block;

	ULONG shared_owners;
	ULONG flags;
} R_QUEUED_WAIT_BLOCK, *PR_QUEUED_WAIT_BLOCK;

static_assert ((sizeof (R_QUEUED_WAIT_BLOCK) % MEMORY_ALLOCATION_ALIGNMENT) == 0);

#define PR_QUEUED_LOCK_INIT {0}

#define PR_QUEUED_WAITER_EXCLUSIVE 0x1
#define PR_QUEUED_WAITER_SPINNING 0x2
#define PR_QUEUED_WAITER_SPINNING_SHIFT 1

#define PR_QUEUED_LOCK_OWNED ((ULONG_PTR)0x1)
#define PR_QUEUED_LOCK_OWNED_SHIFT 0
#define PR_QUEUED_LOCK_WAITERS ((ULONG_PTR)0x2)

// Valid only if Waiters = 0
#define PR_QUEUED_LOCK_SHARED_INC ((ULONG_PTR)0x4)
#define PR_QUEUED_LOCK_SHARED_SHIFT 2

// Valid only if Waiters = 1
#define PR_QUEUED_LOCK_TRAVERSING ((ULONG_PTR)0x4)
#define PR_QUEUED_LOCK_MULTIPLE_SHARED ((ULONG_PTR)0x8)

#define PR_QUEUED_LOCK_FLAGS ((ULONG_PTR)0xF)

#define r_queuedlock_getsharedowners(value) \
	((ULONG_PTR)(value) >> PR_QUEUED_LOCK_SHARED_SHIFT)

#define r_queuedlock_getwaitblock(value) \
	((PR_QUEUED_WAIT_BLOCK)((ULONG_PTR)(value) & ~PR_QUEUED_LOCK_FLAGS))

typedef struct R_QUEUED_LOCK R_CONDITION, *PR_CONDITION;

typedef struct R_RUNDOWN_WAIT_BLOCK
{
	volatile ULONG_PTR count;
} R_RUNDOWN_WAIT_BLOCK, *PR_RUNDOWN_WAIT_BLOCK;

typedef struct R_QUEUED_LOCK R_RUNDOWN_PROTECT, *PR_RUNDOWN_PROTECT;

#define PR_RUNDOWN_ACTIVE 0x1
#define PR_RUNDOWN_REF_SHIFT 1
#define PR_RUNDOWN_REF_INC 0x2

typedef VOID (NTAPI *PR_WORKQUEUE_FUNCTION) (
	_In_opt_ PVOID arglist
	);

typedef struct R_ENVIRONMENT
{
	KPRIORITY base_priority : 6; // Base priority increment
	ULONG io_priority : 3;
	ULONG page_priority : 3;
	ULONG spare_bits : 20;
} R_ENVIRONMENT, *PR_ENVIRONMENT;

typedef struct R_WORKQUEUE_ITEM
{
	LIST_ENTRY list_entry;
	PR_WORKQUEUE_FUNCTION base_address;
	PVOID context;
} R_WORKQUEUE_ITEM, *PR_WORKQUEUE_ITEM;

typedef struct R_WORKQUEUE
{
	LIST_ENTRY queue_list_head;

	R_QUEUED_LOCK queue_lock;
	R_QUEUED_LOCK state_lock;

	R_RUNDOWN_PROTECT rundown_protect;
	R_CONDITION queue_empty_condition;

	R_ENVIRONMENT environment;
	PVOID thread_name; // PR_STRING

	HANDLE hsemaphore;

	ULONG minimum_threads;
	ULONG maximum_threads;

	volatile ULONG current_threads;
	volatile ULONG busy_count;

	BOOLEAN is_terminating;
} R_WORKQUEUE, *PR_WORKQUEUE;

typedef VOID (NTAPI *PR_OBJECT_CLEANUP_CALLBACK) (
	_In_ PVOID object_body
	);

typedef struct R_OBJECT_HEADER
{
	struct
	{
		PR_OBJECT_CLEANUP_CALLBACK cleanup_callback;

		volatile LONG ref_count;
	};

	QUAD_PTR body;
} R_OBJECT_HEADER, *PR_OBJECT_HEADER;

#define PR_OBJECT_HEADER_TO_OBJECT(object_header) (&((PR_OBJECT_HEADER)(object_header))->body)

#define PR_OBJECT_TO_OBJECT_HEADER(object) (CONTAINING_RECORD((object), R_OBJECT_HEADER, body))

typedef struct R_BYTEREF
{
	ULONG_PTR length;
	LPSTR buffer;
} R_BYTEREF, *PR_BYTEREF;

typedef struct R_BYTE
{
	union
	{
		R_BYTEREF sr;

		struct
		{
			ULONG_PTR length;
			LPSTR buffer;
		};
	};

	CHAR data[1];
} R_BYTE, *PR_BYTE;

typedef PR_BYTE *PR_BYTE_PTR;

typedef struct R_STRINGREF
{
	ULONG_PTR length;
	LPWSTR buffer;
} R_STRINGREF, *PR_STRINGREF;

typedef struct R_STRING
{
	union
	{
		R_STRINGREF sr;

		struct
		{
			ULONG_PTR length;
			LPWSTR buffer;
		};
	};

	WCHAR data[1];
} R_STRING, *PR_STRING;

typedef PR_STRING *PR_STRING_PTR;

#define PR_STRINGREF_INIT(string) { sizeof(string) - sizeof(UNICODE_NULL), (string) }

typedef struct R_STRINGBUILDER
{
	PR_STRING string;
	ULONG_PTR allocated_length;
} R_STRINGBUILDER, *PR_STRINGBUILDER;

typedef struct R_ARRAY
{
	PR_OBJECT_CLEANUP_CALLBACK cleanup_callback;
	ULONG_PTR allocated_count;
	ULONG_PTR count;
	ULONG_PTR item_size;
	PVOID items;
} R_ARRAY, *PR_ARRAY;

typedef PR_ARRAY *PR_ARRAY_PTR;

typedef struct R_LIST
{
	PR_OBJECT_CLEANUP_CALLBACK cleanup_callback;
	ULONG_PTR allocated_count;
	ULONG_PTR count;
	PVOID_PTR items;
} R_LIST, *PR_LIST;

typedef struct R_HASHTABLE_ENTRY
{
	ULONG_PTR next;
	ULONG_PTR hash_code;
	QUAD_PTR body;
} R_HASHTABLE_ENTRY, *PR_HASHTABLE_ENTRY;

typedef struct R_HASHTABLE
{
	PR_OBJECT_CLEANUP_CALLBACK cleanup_callback;
	PULONG_PTR buckets;
	PVOID entries;
	ULONG_PTR free_entry;
	ULONG_PTR next_entry;
	ULONG_PTR entry_size;
	ULONG_PTR allocated_buckets;
	ULONG_PTR allocated_entries;
	ULONG_PTR count;
} R_HASHTABLE, *PR_HASHTABLE;

typedef PR_HASHTABLE *PR_HASHTABLE_PTR;

#define PR_HASHTABLE_ENTRY_SIZE(inner_size) \
	(UFIELD_OFFSET(R_HASHTABLE_ENTRY, body) + (inner_size))

#define PR_HASHTABLE_GET_ENTRY(hashtable, index) \
	((PR_HASHTABLE_ENTRY)PTR_ADD_OFFSET((hashtable)->entries, PR_HASHTABLE_ENTRY_SIZE((hashtable)->entry_size) * (index)))

#define PR_HASHTABLE_INIT_VALUE 0xFF

typedef struct R_OBJECT_POINTER
{
	PVOID object_body;
} R_OBJECT_POINTER, *PR_OBJECT_POINTER;

typedef struct R_STORAGE
{
	ULONG length;
	PVOID buffer;
} R_STORAGE, *PR_STORAGE;

#define PR_MAKE_VERSION_ULONG64(major, minor, build, revision) \
	(((ULONG64)(major) << 48) | \
	((ULONG64)(minor) << 32) | \
	((ULONG64)(build) << 16) | \
	((ULONG64)(revision) << 0))

#define PR_TRIM_START_ONLY 0x0001
#define PR_TRIM_END_ONLY 0x0002

typedef struct R_CRYPT_CONTEXT
{
	BCRYPT_ALG_HANDLE alg_handle;

	union
	{
		BCRYPT_HASH_HANDLE hash_handle;
		BCRYPT_KEY_HANDLE key_handle;
	} u;

	PR_BYTE object_data; // cipher: key object, hashing: hash object
	PR_BYTE block_data; // cipher: block iv, hashing: hash value

	BOOLEAN is_hashing;
} R_CRYPT_CONTEXT, *PR_CRYPT_CONTEXT;

#define WINDOWS_ANCIENT 0x0000
#define WINDOWS_10_TH1 0x0A00 // build 10240 [TH1]
#define WINDOWS_10_TH2 0x0A01 // build 10586 [TH2]
#define WINDOWS_10_RS1 0x0A02 // build 14393 [RS1]
#define WINDOWS_10_RS2 0x0A03 // build 15063 [RS2]
#define WINDOWS_10_RS3 0x0A04 // build 16299 [RS3]
#define WINDOWS_10_RS4 0x0A05 // build 17134 [RS4]
#define WINDOWS_10_RS5 0x0A06 // build 17763 [RS5]
#define WINDOWS_10_19H1 0x0A07 // build 18362 [19H1]
#define WINDOWS_10_19H2 0x0A08 // build 18363 [19H2]
#define WINDOWS_10_20H1 0x0A09 // build 19041 [20H1]
#define WINDOWS_10_20H2 0x0A0A // build 19042 [20H2]
#define WINDOWS_10_21H1 0x0A0B // build 19043 [21H1]
#define WINDOWS_10_21H2 0x0A0C // build 19044 [21H2]
#define WINDOWS_10_22H2 0x0A0D // build 19045 [22H2]
#define WINDOWS_11_21H2 0x0B00 // build 22000 [21H2]
#define WINDOWS_11_22H2 0x0B01 // build 22621 [22H2]
#define WINDOWS_11_23H2 0x0B02 // build 22631 [23H2]
#define WINDOWS_11_24H2 0x0B03 // build 26100 [24H2]
#define WINDOWS_NEW ULONG_MAX

#define WINDOWS_11 WINDOWS_11_21H2

typedef struct R_THREAD_CONTEXT
{
	PUSER_THREAD_START_ROUTINE base_address;
	PVOID arglist;
} R_THREAD_CONTEXT, *PR_THREAD_CONTEXT;

typedef struct R_TOKEN_ATTRIBUTES
{
	PSID token_sid;

	struct
	{
		ULONG is_elevated : 1;
		ULONG spare_bits : 31;
	};

	ULONG reserved;
} R_TOKEN_ATTRIBUTES, *PR_TOKEN_ATTRIBUTES;

typedef struct R_FILE_DIALOG
{
	IFileDialog *ifd;

	ULONG flags;
} R_FILE_DIALOG, *PR_FILE_DIALOG;

#define PR_FILEDIALOG_OPENDIR 0x0001
#define PR_FILEDIALOG_OPENFILE 0x0002
#define PR_FILEDIALOG_SAVEFILE 0x0004

typedef struct R_SIZE
{
	LONG cx;
	LONG cy;
} R_SIZE, *PR_SIZE;

C_ASSERT (sizeof (R_SIZE) == sizeof (POINT));

C_ASSERT (FIELD_OFFSET (R_SIZE, cx) == FIELD_OFFSET (POINT, x));
C_ASSERT (FIELD_OFFSET (R_SIZE, cy) == FIELD_OFFSET (POINT, y));

typedef struct R_RECTANGLE
{
	union
	{
		R_SIZE position;

		struct
		{
			LONG left;
			LONG top;
		};
	};

	union
	{
		R_SIZE size;

		struct
		{
			LONG width;
			LONG height;
		};
	};
} R_RECTANGLE, *PR_RECTANGLE;

C_ASSERT (sizeof (R_RECTANGLE) == sizeof (RECT));

C_ASSERT (FIELD_OFFSET (R_RECTANGLE, left) == FIELD_OFFSET (RECT, left));
C_ASSERT (FIELD_OFFSET (R_RECTANGLE, top) == FIELD_OFFSET (RECT, top));
C_ASSERT (FIELD_OFFSET (R_RECTANGLE, width) == FIELD_OFFSET (RECT, right));
C_ASSERT (FIELD_OFFSET (R_RECTANGLE, height) == FIELD_OFFSET (RECT, bottom));

typedef struct R_LAYOUT_ITEM
{
	HWND hwnd;
	HDWP defer_handle;
	struct R_LAYOUT_ITEM *parent_item;
	R_RECTANGLE rect;
	R_RECTANGLE prev_rect;
	ULONG number_of_children;
	ULONG flags;

	// a scrolling page: its children keep right_inset free, are laid out at least min_height high
	// (both at 96 dpi) and follow the position of its scroll bar
	LONG min_height;
	LONG right_inset;
	LONG prev_right_inset;
	LONG next_right_inset;
} R_LAYOUT_ITEM, *PR_LAYOUT_ITEM;

typedef struct R_LAYOUT_MANAGER
{
	R_LAYOUT_ITEM root_item;
	R_SIZE original_size;
	PR_LIST list;
	LONG dpi_value;
} R_LAYOUT_MANAGER, *PR_LAYOUT_MANAGER;

typedef struct R_LAYOUT_ENUM
{
	PR_LAYOUT_MANAGER layout_manager;
	PR_LAYOUT_ITEM layout_item;
	HWND root_hwnd;
} R_LAYOUT_ENUM, *PR_LAYOUT_ENUM;

#define PR_LAYOUT_ANCHOR_LEFT 0x0001
#define PR_LAYOUT_ANCHOR_TOP 0x0002
#define PR_LAYOUT_ANCHOR_RIGHT 0x0004
#define PR_LAYOUT_ANCHOR_BOTTOM 0x0008

#define PR_LAYOUT_DOCK_LEFT 0x0010
#define PR_LAYOUT_DOCK_TOP 0x0020
#define PR_LAYOUT_DOCK_RIGHT 0x0040
#define PR_LAYOUT_DOCK_BOTTOM 0x0080

#define PR_LAYOUT_ANCHOR_ALL 0x00FF

#define PR_LAYOUT_FORCE_INVALIDATE 0x1000

// send WM_SIZE message on resize
#define PR_LAYOUT_SEND_NOTIFY 0x2000

#define PR_LAYOUT_NO_ANCHOR 0x4000

// internal: item was already moved in the current resize pass
#define PR_LAYOUT_RESIZED 0x8000

typedef BOOLEAN (NTAPI *PR_INET_DOWNLOAD_CALLBACK) (
	_In_ ULONG total_written,
	_In_ ULONG total_length,
	_In_opt_ PVOID lparam
	);

typedef struct R_DOWNLOAD_INFO
{
	union
	{
		HANDLE hfile;
		PR_STRING string;
	};

	PR_INET_DOWNLOAD_CALLBACK download_callback;
	PVOID lparam;

	BOOLEAN is_savetofile;
} R_DOWNLOAD_INFO, *PR_DOWNLOAD_INFO;

typedef struct R_URLPARTS
{
	PR_STRING host;
	PR_STRING path;
	PR_STRING user;
	PR_STRING pass;

	INTERNET_SCHEME scheme;
	INTERNET_PORT port;
} R_URLPARTS, *PR_URLPARTS;

#define PR_URLPARTS_SCHEME 0x0001
#define PR_URLPARTS_HOST 0x0002
#define PR_URLPARTS_PORT 0x0004
#define PR_URLPARTS_PATH 0x0008
#define PR_URLPARTS_USER 0x0010
#define PR_URLPARTS_PASS 0x0020

#define PR_LANG_TO_LCID(lang_id,codepage_id) (((lang_id) << 16) + (codepage_id))

typedef struct R_VERSION_TRANSLATION
{
	WORD lang_id;
	WORD code_page;
} R_VERSION_TRANSLATION, *PR_VERSION_TRANSLATION;

typedef IStream *PR_XML_STREAM;

typedef struct R_XML_LIBRARY
{
	union
	{
		IXmlReader *reader;
		IXmlWriter *writer;
	};

	PR_XML_STREAM hstream;

	HRESULT write_status;

	BOOLEAN is_reader;
} R_XML_LIBRARY, *PR_XML_LIBRARY;

typedef struct R_LOCALE_FALLBACK_ENTRY
{
	LPCWSTR name;
	LPCWSTR value;
} R_LOCALE_FALLBACK_ENTRY, *PR_LOCALE_FALLBACK_ENTRY;

typedef VOID (NTAPI *PR_LOG_CALLBACK) (
	_In_ R_LOG_LEVEL log_level,
	_In_ LPCGUID tray_guid,
	_In_ LONG64 timestamp
	);

typedef VOID (NTAPI *PR_LOCALE_CALLBACK) (
	VOID
	);

// registered with r_app_setinfo before anything reads it; the strings must live as long as the
// process (string literals)
typedef struct R_APP_INFO
{
	LPCWSTR name;
	LPCWSTR name_short; // the names of the ini, the language file, the folders and the mutant
	LPCWSTR version;
	LPCWSTR website_url;

	// sent by r_wnd_message_settingchange on new window metrics to set texts, fonts and sizes again;
	// 0: none
	UINT localize_msg;

	// posted by r_tray_popup to the window of a balloon asked for on another thread, with an
	// allocated NOTIFYICONDATA for r_tray_popupposted: the shell drops a balloon when the thread
	// that showed it ends; 0: shown on the calling thread
	UINT tray_popup_msg;

	// FALSE when the arguments came from another program and the switch may not be believed
	BOOLEAN is_portable_switch;

	PR_LOG_CALLBACK log_callback;
	PR_LOCALE_CALLBACK locale_callback;
	VOID (NTAPI *config_error) (NTSTATUS status);
} R_APP_INFO, *PR_APP_INFO;

typedef struct APP_GLOBAL_CONFIG
{
	R_APP_INFO info;

	struct
	{
		R_QUEUED_LOCK lock;
		PR_HASHTABLE table;
		PR_LIST available_list;

		PR_STRING resource_name;
		PR_STRING default_name;
		PR_STRING current_name;

		CONST R_LOCALE_FALLBACK_ENTRY *fallback_map;
		ULONG fallback_map_count;
	} locale;

	struct
	{
		R_QUEUED_LOCK lock;
		PR_HASHTABLE table;
		BOOLEAN is_readonly;
	} config;
} APP_GLOBAL_CONFIG, *PAPP_GLOBAL_CONFIG;
