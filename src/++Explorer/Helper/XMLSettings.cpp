/******************************************************************
 *
 * Project: Helper
 * File: XMLSettings.cpp
 * License: GPL - See COPYING in the top level directory
 *
 * XML helper functions. Intended to be used when
 * reading from/writing to an XML file.
 *
 * Written by David Erceg
 * www.explorerplusplus.com
 *
 *****************************************************************/

#include "stdafx.h"
#include "XMLSettings.h"
#include "Macros.h"


/* Helper function to create a DOM instance. */
MSXML2::IXMLDOMDocument *NXMLSettings::DomFromCOM()
{
	HRESULT					hr;
	MSXML2::IXMLDOMDocument	*pxmldoc = NULL;

	hr = CoCreateInstance(__uuidof(MSXML2::DOMDocument30),NULL,CLSCTX_INPROC_SERVER,
		__uuidof(MSXML2::IXMLDOMDocument),reinterpret_cast<LPVOID *>(&pxmldoc));

	if(SUCCEEDED(hr))
	{
		pxmldoc->put_async(VARIANT_FALSE);
		pxmldoc->put_validateOnParse(VARIANT_FALSE);
		pxmldoc->put_resolveExternals(VARIANT_FALSE);
		pxmldoc->put_preserveWhiteSpace(VARIANT_TRUE);
	}

	return pxmldoc;
}

void NXMLSettings::WriteStandardSetting(MSXML2::IXMLDOMDocument *pXMLDom,
MSXML2::IXMLDOMElement *pGrandparentNode,TCHAR *szElementName,
TCHAR *szAttributeName,TCHAR *szAttributeValue)
{
	MSXML2::IXMLDOMElement		*pParentNode = NULL;
	MSXML2::IXMLDOMAttribute	*pa = NULL;
	MSXML2::IXMLDOMAttribute	*pa1 = NULL;
	BSTR						bstr = NULL;
	BSTR						bstr_wsntt = SysAllocString(L"\n\t\t");
	VARIANT						var;

	bstr = SysAllocString(szElementName);
	pXMLDom->createElement(bstr,&pParentNode);
	SysFreeString(bstr);
	bstr = NULL;

	NXMLSettings::AddWhiteSpaceToNode(pXMLDom,bstr_wsntt,pParentNode);

	/* This will form an attribute of the form:
	name="AttributeName" */
	bstr = SysAllocString(L"name");

	var = NXMLSettings::VariantString(szAttributeName);

	pXMLDom->createAttribute(bstr,&pa);
	pa->put_value(var);
	pParentNode->setAttributeNode(pa,&pa1);
	SysFreeString(bstr);
	bstr = NULL;

	if (pa1)
	{
		pa1->Release();
		pa1 = NULL;
	}

	pa->Release();
	pa = NULL;
	VariantClear(&var);

	bstr = SysAllocString(szAttributeValue);
	pParentNode->put_text(bstr);
	SysFreeString(bstr);
	bstr = NULL;

	SysFreeString(bstr_wsntt);
	bstr_wsntt = NULL;

	NXMLSettings::AppendChildToParent(pParentNode,pGrandparentNode);

	pParentNode->Release();
	pParentNode = NULL;
}

VARIANT NXMLSettings::VariantString(const WCHAR *str)
{
	VARIANT	var;

	VariantInit(&var);
	V_BSTR(&var) = SysAllocString(str);
	V_VT(&var) = VT_BSTR;

	return var;
}

/* Helper function to append a whitespace text node to a
specified element. */
void NXMLSettings::AddWhiteSpaceToNode(MSXML2::IXMLDOMDocument* pDom,
BSTR bstrWs,MSXML2::IXMLDOMNode *pNode)
{
	MSXML2::IXMLDOMText	*pws = NULL;
	MSXML2::IXMLDOMNode	*pBuf = NULL;

	pDom->createTextNode(bstrWs,&pws);
	pNode->appendChild(pws,&pBuf);

	if(pws)
		pws->Release();

	pws = NULL;

	if(pBuf)
		pBuf->Release();

	pBuf = NULL;
}

/* Helper function to append a child to a parent node. */
void NXMLSettings::AppendChildToParent(MSXML2::IXMLDOMNode *pChild, MSXML2::IXMLDOMNode *pParent)
{
	MSXML2::IXMLDOMNode	*pNode = NULL;

	pParent->appendChild(pChild, &pNode);

	if(pNode)
		pNode->Release();

	pNode = NULL;
}

void NXMLSettings::AddAttributeToNode(MSXML2::IXMLDOMDocument *pXMLDom,
MSXML2::IXMLDOMElement *pParentNode,const WCHAR *wszAttributeName,
const WCHAR *wszAttributeValue)
{
	MSXML2::IXMLDOMAttribute	*pa = NULL;
	MSXML2::IXMLDOMAttribute	*pa1 = NULL;
	BSTR						bstr = NULL;
	VARIANT						var;

	bstr = SysAllocString(wszAttributeName);

	var = VariantString(wszAttributeValue);

	pXMLDom->createAttribute(bstr,&pa);
	pa->put_value(var);
	pParentNode->setAttributeNode(pa,&pa1);

	SysFreeString(bstr);
	bstr = NULL;

	if(pa1)
	{
		pa1->Release();
		pa1 = NULL;
	}

	pa->Release();
	pa = NULL;

	VariantClear(&var);
}

void NXMLSettings::AddStringListToNode(MSXML2::IXMLDOMDocument *pXMLDom,MSXML2::IXMLDOMElement *pParentNode,
					BSTR szKeyName,BSTR szEntryName,const std::list<std::wstring> &strList, bool bAddTabbing)
{
	MSXML2::IXMLDOMElement *pTempNode;
	pXMLDom->createElement(szKeyName,&pTempNode);
	TCHAR szNodeName[64];
	int i = 0;
	for each (auto str in strList)
	{
		StringCchPrintf(szNodeName,SIZEOF_ARRAY(szNodeName),_T("%s%03d"),szEntryName,i++);
		NXMLSettings::AddAttributeToNode(pXMLDom,pTempNode,szNodeName,str.c_str());
	}

	NXMLSettings::AddWhiteSpaceToNode(pXMLDom,_T("\n\t\t\t"),pParentNode);
	NXMLSettings::AppendChildToParent(pTempNode, pParentNode);

	if (bAddTabbing)
	{
		NXMLSettings::AddWhiteSpaceToNode(pXMLDom,_T("\n\t\t"),pParentNode);
	}

	pTempNode->Release();
}

void NXMLSettings::CreateElementNode(MSXML2::IXMLDOMDocument *pXMLDom,
MSXML2::IXMLDOMElement **pParentNode,
MSXML2::IXMLDOMElement *pGrandparentNode,const WCHAR *szElementName,
const WCHAR *szAttributeName)
{
	MSXML2::IXMLDOMAttribute	*pa = NULL;
	MSXML2::IXMLDOMAttribute	*pa1 = NULL;
	BSTR						bstr = NULL;
	VARIANT						var;

	bstr = SysAllocString(szElementName);
	pXMLDom->createElement(bstr,pParentNode);
	SysFreeString(bstr);
	bstr = NULL;

	bstr = SysAllocString(L"name");

	var = VariantString(szAttributeName);

	pXMLDom->createAttribute(bstr,&pa);
	pa->put_value(var);
	(*pParentNode)->setAttributeNode(pa,&pa1);

	SysFreeString(bstr);
	bstr = NULL;

	if (pa1)
	{
		pa1->Release();
		pa1 = NULL;
	}

	pa->Release();
	pa = NULL;

	VariantClear(&var);

	AppendChildToParent(*pParentNode,pGrandparentNode);
}

WCHAR *NXMLSettings::EncodeBoolValue(BOOL bValue)
{
	static WCHAR yes[]=_T("yes");
	static WCHAR no[]=_T("no");
	if(bValue)
		return yes;
	return no;
}

BOOL NXMLSettings::DecodeBoolValue(WCHAR *wszValue)
{
	if (lstrcmp(wszValue,L"yes")==0)
		return TRUE;
	return FALSE;
}

WCHAR *NXMLSettings::EncodeIntValue(int iValue)
{
	static WCHAR wszDest[64];

	_itow_s(iValue,wszDest,
		SIZEOF_ARRAY(wszDest),10);

	return wszDest;
}

int NXMLSettings::DecodeIntValue(WCHAR *wszValue)
{
	return _wtoi(wszValue);
}

void NXMLSettings::ReleaseDOMElement(MSXML2::IXMLDOMElement **ppDOMElement)
{
	if (ppDOMElement && *ppDOMElement)
	{
		(*ppDOMElement)->Release();
		*ppDOMElement = NULL;
	}
}

void NXMLSettings::ReleaseNode(MSXML2::IXMLDOMNode **ppNode)
{
	if (ppNode && *ppNode)
	{
		(*ppNode)->Release();
		*ppNode = NULL;
	}
}

void NXMLSettings::ReleaseNodeList(MSXML2::IXMLDOMNodeList **ppNodeList)
{
	if (ppNodeList && *ppNodeList)
	{
		(*ppNodeList)->Release();
		*ppNodeList = NULL;
	}
}

void NXMLSettings::ReleaseNamedNodeMap(MSXML2::IXMLDOMNamedNodeMap **ppNamedNodeMap)
{
	if (ppNamedNodeMap && *ppNamedNodeMap)
	{
		(*ppNamedNodeMap)->Release();
		*ppNamedNodeMap = NULL;
	}
}

