#include "stdafx.h"
#include "XMLSettings.h"
#include "Macros.h"


MSXML2::IXMLDOMDocument *NXMLSettings::DomFromCOM()
{
	MSXML2::IXMLDOMDocument	*pxmldoc=NULL;

	HRESULT hr=CoCreateInstance(__uuidof(MSXML2::DOMDocument30),NULL,CLSCTX_INPROC_SERVER,__uuidof(MSXML2::IXMLDOMDocument),(LPVOID*)(&pxmldoc));
	if(SUCCEEDED(hr))
	{
		pxmldoc->put_async(VARIANT_FALSE);
		pxmldoc->put_validateOnParse(VARIANT_FALSE);
		pxmldoc->put_resolveExternals(VARIANT_FALSE);
		pxmldoc->put_preserveWhiteSpace(VARIANT_TRUE);
	}
	return pxmldoc;
}

void NXMLSettings::WriteStandardSetting(MSXML2::IXMLDOMDocument *pXMLDom,MSXML2::IXMLDOMElement *pGrandparentNode,TCHAR *szElementName,
																				TCHAR *szAttributeName,TCHAR *szAttributeValue)
{
	MSXML2::IXMLDOMElement *pParentNode;
	pXMLDom->createElement(szElementName,&pParentNode);
	NXMLSettings::AddWhiteSpaceToNode(pXMLDom,_T("\n\t\t"),pParentNode);
	VARIANT var=NXMLSettings::VariantString(szAttributeName);
	MSXML2::IXMLDOMAttribute *pa;
	pXMLDom->createAttribute(_T("name"),&pa);
	pa->put_value(var);
	pParentNode->setAttributeNode(pa,NULL);
	ReleasePointer<MSXML2::IXMLDOMAttribute>(pa);
	VariantClear(&var);
	pParentNode->put_text(szAttributeValue);
	pGrandparentNode->appendChild(pParentNode,NULL);
	ReleasePointer<MSXML2::IXMLDOMElement>(pParentNode);
}

VARIANT NXMLSettings::VariantString(const WCHAR *str)
{
	VARIANT	var;
	VariantInit(&var);
	V_BSTR(&var)=SysAllocString(str);
	V_VT(&var)=VT_BSTR;
	return var;
}

void NXMLSettings::AddWhiteSpaceToNode(MSXML2::IXMLDOMDocument* pDom,BSTR bstrWs,MSXML2::IXMLDOMNode *pNode)
{
	MSXML2::IXMLDOMText	*pws;
	MSXML2::IXMLDOMNode	*pBuf;
	pDom->createTextNode(bstrWs,&pws);
	pNode->appendChild(pws,&pBuf);
	ReleasePointer<MSXML2::IXMLDOMText>(pws);
	ReleasePointer<MSXML2::IXMLDOMNode>(pBuf);
}

void NXMLSettings::AddAttributeToNode(MSXML2::IXMLDOMDocument *pXMLDom,MSXML2::IXMLDOMElement *pParentNode,
																			const WCHAR *wszAttributeName,const WCHAR *wszAttributeValue)
{
	BSTR bstr=SysAllocString(wszAttributeName);
	VARIANT var=VariantString(wszAttributeValue);
	MSXML2::IXMLDOMAttribute *pa;
	pXMLDom->createAttribute(bstr,&pa);
	pa->put_value(var);
	pParentNode->setAttributeNode(pa,NULL);
	ReleasePointer<MSXML2::IXMLDOMAttribute>(pa);
	SysFreeString(bstr);
	VariantClear(&var);
}

void NXMLSettings::AddStringListToNode(MSXML2::IXMLDOMDocument *pXMLDom,MSXML2::IXMLDOMElement *pParentNode,
																			 BSTR szKeyName,BSTR szEntryName,const std::list<std::wstring> &strList)
{
	MSXML2::IXMLDOMElement *pTempNode;
	pXMLDom->createElement(szKeyName,&pTempNode);
	int i=0;
	for each (auto str in strList)
	{
		TCHAR szNodeName[64];
		StringCchPrintf(szNodeName,SIZEOF_ARRAY(szNodeName),_T("%s%03d"),szEntryName,i++);
		NXMLSettings::AddAttributeToNode(pXMLDom,pTempNode,szNodeName,str.c_str());
	}
	NXMLSettings::AddWhiteSpaceToNode(pXMLDom,_T("\n\t\t\t"),pParentNode);
	pParentNode->appendChild(pTempNode,NULL);
	ReleasePointer<MSXML2::IXMLDOMElement>(pTempNode);
}

void NXMLSettings::CreateElementNode(MSXML2::IXMLDOMDocument *pXMLDom,MSXML2::IXMLDOMElement **pParentNode,
																		 MSXML2::IXMLDOMElement *pGrandparentNode,const WCHAR *szElementName,const WCHAR *szAttributeName)
{
	pXMLDom->createElement(BSTR(szElementName),pParentNode);
	VARIANT var=VariantString(szAttributeName);
	MSXML2::IXMLDOMAttribute *pa;
	pXMLDom->createAttribute(_T("name"),&pa);
	pa->put_value(var);
	(*pParentNode)->setAttributeNode(pa,NULL);
	ReleasePointer<MSXML2::IXMLDOMAttribute>(pa);
	VariantClear(&var);
	pGrandparentNode->appendChild(*pParentNode,NULL);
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
	_itow_s(iValue,wszDest,SIZEOF_ARRAY(wszDest),10);
	return wszDest;
}

int NXMLSettings::DecodeIntValue(WCHAR *wszValue)
{
	return _wtoi(wszValue);
}

