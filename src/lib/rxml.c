// rxml.c
// project sdk library
//
// Copyright (c) 2012-2025 Henry++

#include "routine.h"

_Success_ (SUCCEEDED (return))
HRESULT r_xml_initializelibrary (
	_Out_ PR_XML_LIBRARY xml_library,
	_In_ BOOLEAN is_reader
)
{
	PVOID pobject;
	HRESULT status;

	RtlSecureZeroMemory (xml_library, sizeof (R_XML_LIBRARY));

	xml_library->is_reader = is_reader;

	if (is_reader)
	{
		status = CreateXmlReader (&IID_IXmlReader, &pobject, NULL);

		if (FAILED (status))
			return status;

		xml_library->reader = pobject;

		IXmlReader_SetProperty (xml_library->reader, XmlReaderProperty_DtdProcessing, DtdProcessing_Prohibit);
	}
	else
	{
		status = CreateXmlWriter (&IID_IXmlWriter, &pobject, NULL);

		if (FAILED (status))
			return status;

		xml_library->writer = pobject;

		IXmlWriter_SetProperty (xml_library->writer, XmlWriterProperty_Indent, TRUE);
		IXmlWriter_SetProperty (xml_library->writer, XmlWriterProperty_CompactEmptyElement, TRUE);
	}

	return status;
}

VOID r_xml_destroylibrary (
	_Inout_ PR_XML_LIBRARY xml_library
)
{
	SAFE_DELETE_STREAM (xml_library->hstream);

	if (xml_library->is_reader)
	{
		if (xml_library->reader)
		{
			IXmlReader_Release (xml_library->reader);

			xml_library->reader = NULL;
		}
	}
	else
	{
		if (xml_library->writer)
		{
			IXmlWriter_Release (xml_library->writer);

			xml_library->writer = NULL;
		}
	}
}

_Success_ (SUCCEEDED (return))
HRESULT r_xml_createfilestream (
	_Inout_ PR_XML_LIBRARY xml_library,
	_In_ LPCWSTR file_path,
	_In_ ULONG mode,
	_In_ BOOL is_create
)
{
	PR_XML_STREAM hstream;
	HRESULT status;

	status = SHCreateStreamOnFileEx (file_path, mode, FILE_ATTRIBUTE_NORMAL, is_create, NULL, &hstream);

	if (FAILED (status))
		return status;

	status = r_xml_setlibrarystream (xml_library, hstream);

	return status;
}

_Success_ (SUCCEEDED (return))
HRESULT r_xml_createstream (
	_Inout_ PR_XML_LIBRARY xml_library,
	_In_reads_bytes_opt_ (buffer_length) LPCVOID buffer,
	_In_ ULONG buffer_length
)
{
	PR_XML_STREAM hstream;
	HRESULT status;

	hstream = SHCreateMemStream (buffer, buffer_length);

	if (!hstream)
		return E_UNEXPECTED;

	status = r_xml_setlibrarystream (xml_library, hstream);

	return status;
}

_Success_ (return)
BOOLEAN r_xml_enumchilditemsbytagname (
	_Inout_ PR_XML_LIBRARY xml_library,
	_In_ LPWSTR tag_name
)
{
	R_STRINGREF sr1;
	R_STRINGREF sr2;
	LPWSTR buffer;
	UINT buffer_length;
	XmlNodeType node_type;
	LONG depth = 0;
	HRESULT status;

	r_obj_initializestringref (&sr2, tag_name);

	// after a match the reader still stands on that element: its content comes first
	if (SUCCEEDED (IXmlReader_GetNodeType (xml_library->reader, &node_type)) && node_type == XmlNodeType_Element && !IXmlReader_IsEmptyElement (xml_library->reader))
	{
		buffer = NULL;

		status = IXmlReader_GetLocalName (xml_library->reader, &buffer, &buffer_length);

		if (FAILED (status) || r_str_isempty (buffer))
			return FALSE;

		r_obj_initializestringref_ex (&sr1, buffer, buffer_length * sizeof (WCHAR));

		if (r_str_isequal (&sr1, &sr2, TRUE))
			depth = 1;
	}

	while (TRUE)
	{
		if (IXmlReader_IsEOF (xml_library->reader))
			return FALSE;

		status = IXmlReader_Read (xml_library->reader, &node_type);

		if (FAILED (status))
			return FALSE;

		if (node_type == XmlNodeType_Element)
		{
			buffer = NULL;

			status = IXmlReader_GetLocalName (xml_library->reader, &buffer, &buffer_length);

			if (FAILED (status))
				return FALSE;

			if (r_str_isempty (buffer))
				return FALSE;

			r_obj_initializestringref_ex (&sr1, buffer, buffer_length * sizeof (WCHAR));

			if (depth == 0 && r_str_isequal (&sr1, &sr2, TRUE))
				return TRUE;

			if (!IXmlReader_IsEmptyElement (xml_library->reader))
				depth += 1;
		}
		else if (node_type == XmlNodeType_EndElement)
		{
			if (depth == 0)
				return FALSE;

			depth -= 1;
		}
	}

	return FALSE;
}

_Success_ (return)
BOOLEAN r_xml_findchildbytagname (
	_Inout_ PR_XML_LIBRARY xml_library,
	_In_ LPWSTR tag_name
)
{
	R_STRINGREF sr1;
	R_STRINGREF sr2;
	LPWSTR buffer;
	UINT buffer_length;
	XmlNodeType node_type;
	HRESULT status;
	LONG depth;

	// only among the direct children of the current element (before the first element, of the
	// root); the stream is not reset, r_xml_findchildbytagname_fromroot starts from the root

	r_obj_initializestringref (&sr1, tag_name);

	depth = 0;

	while (TRUE)
	{
		if (IXmlReader_IsEOF (xml_library->reader))
			return FALSE;

		status = IXmlReader_Read (xml_library->reader, &node_type);

		if (FAILED (status))
			return FALSE;

		if (node_type == XmlNodeType_Element)
		{
			if (IXmlReader_IsEmptyElement (xml_library->reader))
				continue;

			if (depth == 0)
			{
				buffer = NULL;

				status = IXmlReader_GetLocalName (xml_library->reader, &buffer, &buffer_length);

				if (FAILED (status) || r_str_isempty (buffer))
					break;

				r_obj_initializestringref_ex (&sr2, buffer, buffer_length * sizeof (WCHAR));

				if (r_str_isequal (&sr1, &sr2, TRUE))
					return TRUE;
			}

			depth += 1;
		}
		else if (node_type == XmlNodeType_EndElement)
		{
			// left the scope we started searching in without a match; do
			// not fall through into sibling scopes further down the document
			if (depth == 0)
				return FALSE;

			depth -= 1;
		}
	}

	return FALSE;
}

_Success_ (return)
BOOLEAN r_xml_findchildbytagname_fromroot (
	_Inout_ PR_XML_LIBRARY xml_library,
	_In_ LPWSTR tag_name
)
{
	r_xml_resetlibrarystream (xml_library);

	return r_xml_findchildbytagname (xml_library, tag_name);
}

// the first child of the current element with a name not in the list; the reader moves on
_Ret_maybenull_
PR_STRING r_xml_findotherchild (
	_Inout_ PR_XML_LIBRARY xml_library,
	_In_reads_ (count) const LPCWSTR names[],
	_In_ ULONG count
)
{
	R_STRINGREF sr;
	LPWSTR buffer;
	UINT buffer_length;
	XmlNodeType node_type;
	ULONG index;
	LONG depth = 0;

	if (IXmlReader_IsEmptyElement (xml_library->reader))
		return NULL;

	while (IXmlReader_Read (xml_library->reader, &node_type) == S_OK)
	{
		if (node_type == XmlNodeType_Element)
		{
			if (depth == 0)
			{
				if (FAILED (IXmlReader_GetLocalName (xml_library->reader, &buffer, &buffer_length)))
					return NULL;

				r_obj_initializestringref_ex (&sr, buffer, buffer_length * sizeof (WCHAR));

				for (index = 0; index < count; index++)
				{
					if (r_str_isequal2 (&sr, (LPWSTR)names[index], TRUE))
						break;
				}

				if (index == count)
					return r_obj_createstring2 (&sr);
			}

			if (!IXmlReader_IsEmptyElement (xml_library->reader))
				depth += 1;
		}
		else if (node_type == XmlNodeType_EndElement)
		{
			if (depth == 0)
				return NULL;

			depth -= 1;
		}
	}

	return NULL;
}

_Ret_maybenull_
PR_STRING r_xml_findotherattribute (
	_Inout_ PR_XML_LIBRARY xml_library,
	_In_reads_ (count) const LPCWSTR names[],
	_In_ ULONG count
)
{
	PR_STRING string = NULL;
	R_STRINGREF sr;
	LPWSTR buffer;
	UINT buffer_length;
	ULONG index;
	HRESULT status;

	status = IXmlReader_MoveToFirstAttribute (xml_library->reader);

	while (status == S_OK && !string)
	{
		if (FAILED (IXmlReader_GetQualifiedName (xml_library->reader, &buffer, &buffer_length)))
			break;

		r_obj_initializestringref_ex (&sr, buffer, buffer_length * sizeof (WCHAR));

		for (index = 0; index < count; index++)
		{
			if (r_str_isequal2 (&sr, (LPWSTR)names[index], FALSE))
				break;
		}

		if (index == count)
			string = r_obj_createstring2 (&sr);

		status = IXmlReader_MoveToNextAttribute (xml_library->reader);
	}

	IXmlReader_MoveToElement (xml_library->reader);

	return string;
}

_Success_ (SUCCEEDED (return))
HRESULT r_xml_readtoend (
	_Inout_ PR_XML_LIBRARY xml_library
)
{
	XmlNodeType node_type;
	HRESULT status;

	status = r_xml_resetlibrarystream (xml_library);

	if (FAILED (status))
		return status;

	// S_FALSE once the document is read completely
	do
	{
		status = IXmlReader_Read (xml_library->reader, &node_type);
	}
	while (status == S_OK);

	return FAILED (status) ? status : S_OK;
}

_Success_ (SUCCEEDED (return))
HRESULT r_xml_getattribute (
	_Inout_ PR_XML_LIBRARY xml_library,
	_In_ LPCWSTR attrib_name,
	_Out_ PR_STRINGREF value
)
{
	LPWSTR value_string = NULL;
	ULONG value_length = 0;
	HRESULT status;

	r_obj_initializestringrefempty (value);

	status = IXmlReader_MoveToAttributeByName (xml_library->reader, attrib_name, NULL);

	// S_FALSE: there is no such attribute
	if (status != S_OK)
		return status;

	status = IXmlReader_GetValue (xml_library->reader, &value_string, &value_length);

	// move back to the element so the next lookup starts from there
	IXmlReader_MoveToElement (xml_library->reader);

	if (FAILED (status))
		return status;

	if (value_length && !r_str_isempty (value_string))
		r_obj_initializestringref_ex (value, value_string, value_length * sizeof (WCHAR));

	return status;
}

_Ret_maybenull_
PR_STRING r_xml_getattribute_string (
	_Inout_ PR_XML_LIBRARY xml_library,
	_In_ LPCWSTR attrib_name
)
{
	R_STRINGREF text_value;

	if (FAILED (r_xml_getattribute (xml_library, attrib_name, &text_value)))
		return NULL;

	if (r_obj_isstringempty2 (&text_value))
		return NULL;

	return r_obj_createstring2 (&text_value);
}

LONG r_xml_getattribute_long (
	_Inout_ PR_XML_LIBRARY xml_library,
	_In_ LPCWSTR attrib_name
)
{
	R_STRINGREF text_value;

	if (FAILED (r_xml_getattribute (xml_library, attrib_name, &text_value)))
		return 0;

	return r_str_tolong (&text_value);
}

LONG64 r_xml_getattribute_long64 (
	_Inout_ PR_XML_LIBRARY xml_library,
	_In_ LPCWSTR attrib_name
)
{
	R_STRINGREF text_value;

	if (FAILED (r_xml_getattribute (xml_library, attrib_name, &text_value)))
		return 0;

	return r_str_tolong64 (&text_value);
}

_Success_ (SUCCEEDED (return))
HRESULT r_xml_parsefile (
	_Inout_ PR_XML_LIBRARY xml_library,
	_In_ LPCWSTR file_path
)
{
	HRESULT status;

	status = r_xml_createfilestream (xml_library, file_path, STGM_READ, FALSE);

	return status;
}

_Success_ (SUCCEEDED (return))
HRESULT r_xml_parsestring (
	_Inout_ PR_XML_LIBRARY xml_library,
	_In_ LPCVOID buffer,
	_In_ ULONG buffer_length
)
{
	HRESULT status;

	status = r_xml_createstream (xml_library, buffer, buffer_length);

	return status;
}

_Success_ (SUCCEEDED (return))
HRESULT r_xml_readstream (
	_Inout_ PR_XML_LIBRARY xml_library,
	_Out_ PR_BYTE_PTR out_buffer
)
{
	ULARGE_INTEGER size;
	PR_BYTE bytes;
	ULONG readed;
	HRESULT status;

	status = IStream_Size (xml_library->hstream, &size);

	if (FAILED (status))
	{
		*out_buffer = NULL;

		return status;
	}

	IStream_Reset (xml_library->hstream);

	bytes = r_obj_createbyte_ex (NULL, size.QuadPart);

	status = ISequentialStream_Read (xml_library->hstream, bytes->buffer, (ULONG)bytes->length, &readed);

	if (SUCCEEDED (status))
	{
		r_obj_setbytelength (bytes, readed);

		*out_buffer = bytes;
	}
	else
	{
		*out_buffer = NULL;

		r_obj_dereference (bytes);
	}

	return status;
}

_Success_ (SUCCEEDED (return))
HRESULT r_xml_resetlibrarystream (
	_Inout_ PR_XML_LIBRARY xml_library
)
{
	HRESULT status;

	if (!xml_library->hstream)
		return E_UNEXPECTED;

	IStream_Reset (xml_library->hstream);

	status = r_xml_setlibrarystream (xml_library, xml_library->hstream);

	return status;
}

_Success_ (SUCCEEDED (return))
HRESULT r_xml_setlibrarystream (
	_Inout_ PR_XML_LIBRARY xml_library,
	_In_ PR_XML_STREAM hstream
)
{
	HRESULT status;

	if (xml_library->hstream && xml_library->hstream != hstream)
		IStream_Release (xml_library->hstream);

	xml_library->hstream = hstream;

	if (xml_library->is_reader)
	{
		status = IXmlReader_SetInput (xml_library->reader, (IUnknown*)hstream);
	}
	else
	{
		status = IXmlWriter_SetOutput (xml_library->writer, (IUnknown*)hstream);

		xml_library->write_status = status;
	}

	return status;
}

static VOID r_xml_setwritestatus (
	_Inout_ PR_XML_LIBRARY xml_library,
	_In_ HRESULT status
)
{
	if (SUCCEEDED (xml_library->write_status))
		xml_library->write_status = status;
}

VOID r_xml_setattribute (
	_Inout_ PR_XML_LIBRARY xml_library,
	_In_ LPCWSTR attrib_name,
	_In_opt_ LPCWSTR value
)
{
	r_xml_setwritestatus (xml_library, IXmlWriter_WriteAttributeString (xml_library->writer, NULL, attrib_name, NULL, value));
}

VOID r_xml_setattribute_boolean (
	_Inout_ PR_XML_LIBRARY xml_library,
	_In_ LPCWSTR name,
	_In_ BOOLEAN value
)
{
	r_xml_setattribute (xml_library, name, value ? L"true" : L"false");
}

VOID r_xml_setattribute_long (
	_Inout_ PR_XML_LIBRARY xml_library,
	_In_ LPCWSTR attrib_name,
	_In_ LONG value
)
{
	WCHAR value_text[64];
	r_str_fromlong (value_text, RTL_NUMBER_OF (value_text), value);

	r_xml_setattribute (xml_library, attrib_name, value_text);
}

VOID r_xml_setattribute_long64 (
	_Inout_ PR_XML_LIBRARY xml_library,
	_In_ LPCWSTR attrib_name,
	_In_ LONG64 value
)
{
	WCHAR value_text[64];
	r_str_fromlong64 (value_text, RTL_NUMBER_OF (value_text), value);

	r_xml_setattribute (xml_library, attrib_name, value_text);
}

VOID r_xml_writestartdocument (
	_Inout_ PR_XML_LIBRARY xml_library
)
{
	r_xml_setwritestatus (xml_library, IXmlWriter_WriteStartDocument (xml_library->writer, XmlStandalone_Omit));
}

_Success_ (SUCCEEDED (return))
HRESULT r_xml_writeenddocument (
	_Inout_ PR_XML_LIBRARY xml_library
)
{
	r_xml_setwritestatus (xml_library, IXmlWriter_WriteEndDocument (xml_library->writer));
	r_xml_setwritestatus (xml_library, IXmlWriter_Flush (xml_library->writer));

	return xml_library->write_status;
}

VOID r_xml_writestartelement (
	_Inout_ PR_XML_LIBRARY xml_library,
	_In_ LPCWSTR name
)
{
	r_xml_setwritestatus (xml_library, IXmlWriter_WriteStartElement (xml_library->writer, NULL, name, NULL));
}

VOID r_xml_writeendelement (
	_Inout_ PR_XML_LIBRARY xml_library
)
{
	r_xml_setwritestatus (xml_library, IXmlWriter_WriteEndElement (xml_library->writer));
}

VOID r_xml_writewhitespace (
	_Inout_ PR_XML_LIBRARY xml_library,
	_In_ LPCWSTR whitespace
)
{
	r_xml_setwritestatus (xml_library, IXmlWriter_WriteWhitespace (xml_library->writer, whitespace));
}
