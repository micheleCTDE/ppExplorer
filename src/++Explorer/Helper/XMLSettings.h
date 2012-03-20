#ifndef XMLSETTINGS_INCLUDED
#define XMLSETTINGS_INCLUDED

#include <list>
#import <msxml3.dll> raw_interfaces_only

namespace NXMLSettings
{
	MSXML2::IXMLDOMDocument	*DomFromCOM();
	VARIANT	VariantString(const WCHAR *str);
	void		AddWhiteSpaceToNode(MSXML2::IXMLDOMDocument* pDom,TCHAR *bstrWs,MSXML2::IXMLDOMNode *pNode);
	void		AddAttribute(MSXML2::IXMLDOMDocument *pXMLDom,MSXML2::IXMLDOMElement *pNode,const WCHAR *wszAttrName,const WCHAR *wszAttrVal);
	void		AddBoolAttribute(MSXML2::IXMLDOMDocument *pXMLDom,MSXML2::IXMLDOMElement *pNode,const WCHAR *wszAttrName,bool bVal);
	void		AddIntAttribute(MSXML2::IXMLDOMDocument *pXMLDom,MSXML2::IXMLDOMElement *pNode,const WCHAR *wszAttrName,int iVal);
	void		AddStringListToNode(MSXML2::IXMLDOMDocument *pXMLDom,MSXML2::IXMLDOMElement *pParentNode,
															TCHAR *szKeyName, TCHAR *szEntryName, const std::list<std::wstring> &strList);
	void		CreateElementNode(MSXML2::IXMLDOMDocument *pXMLDom,MSXML2::IXMLDOMElement **pParentNode,MSXML2::IXMLDOMElement *pGrandparentNode,
														const WCHAR *szElementName,const WCHAR *szAttributeName);
}

#endif