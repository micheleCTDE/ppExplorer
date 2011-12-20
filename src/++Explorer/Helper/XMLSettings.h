#ifndef XMLSETTINGS_INCLUDED
#define XMLSETTINGS_INCLUDED

#import <msxml3.dll> raw_interfaces_only

namespace NXMLSettings
{
	MSXML2::IXMLDOMDocument	*DomFromCOM();
	VARIANT	VariantString(const WCHAR *str);
	void		AddWhiteSpaceToNode(MSXML2::IXMLDOMDocument* pDom,BSTR bstrWs,MSXML2::IXMLDOMNode *pNode);
	void		AddAttributeToNode(MSXML2::IXMLDOMDocument *pXMLDom,MSXML2::IXMLDOMElement *pNode,const WCHAR *wszAttrName,const WCHAR *wszAttrVal);
	void		AddBoolAttributeToNode(MSXML2::IXMLDOMDocument *pXMLDom,MSXML2::IXMLDOMElement *pNode,const WCHAR *wszAttrName,bool bVal);
	void		AddIntAttributeToNode(MSXML2::IXMLDOMDocument *pXMLDom,MSXML2::IXMLDOMElement *pNode,const WCHAR *wszAttrName,int iVal);
	void		AddStringListToNode(MSXML2::IXMLDOMDocument *pXMLDom,MSXML2::IXMLDOMElement *pParentNode,
															BSTR szKeyName, BSTR szEntryName, const std::list<std::wstring> &strList);
	void		CreateElementNode(MSXML2::IXMLDOMDocument *pXMLDom,MSXML2::IXMLDOMElement **pParentNode,MSXML2::IXMLDOMElement *pGrandparentNode,
														const WCHAR *szElementName,const WCHAR *szAttributeName);
}

#endif