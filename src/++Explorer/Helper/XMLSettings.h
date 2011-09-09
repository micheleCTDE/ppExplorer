#ifndef XMLSETTINGS_INCLUDED
#define XMLSETTINGS_INCLUDED

#import <msxml3.dll> raw_interfaces_only

namespace NXMLSettings
{
	MSXML2::IXMLDOMDocument	*DomFromCOM();
	void		WriteStandardSetting(MSXML2::IXMLDOMDocument *pXMLDom,MSXML2::IXMLDOMElement *pGrandparentNode,TCHAR *szElementName,TCHAR *szAttributeName,TCHAR *szAttributeValue);
	VARIANT	VariantString(const WCHAR *str);
	void		AddWhiteSpaceToNode(MSXML2::IXMLDOMDocument* pDom,BSTR bstrWs,MSXML2::IXMLDOMNode *pNode);
	void		AppendChildToParent(MSXML2::IXMLDOMNode *pChild, MSXML2::IXMLDOMNode *pParent);
	void		AddAttributeToNode(MSXML2::IXMLDOMDocument *pXMLDom,MSXML2::IXMLDOMElement *pParentNode,const WCHAR *wszAttributeName,const WCHAR *wszAttributeValue);
	void		AddStringListToNode(MSXML2::IXMLDOMDocument *pXMLDom,MSXML2::IXMLDOMElement *pParentNode,
		            BSTR szKeyName, BSTR szEntryName, const std::list<std::wstring> &strList,bool bAddTabbing);
	void		CreateElementNode(MSXML2::IXMLDOMDocument *pXMLDom,MSXML2::IXMLDOMElement **pParentNode,MSXML2::IXMLDOMElement *pGrandparentNode,const WCHAR *szElementName,const WCHAR *szAttributeName);
	WCHAR*	EncodeBoolValue(BOOL bValue);
	BOOL		DecodeBoolValue(WCHAR *wszValue);
	WCHAR*	EncodeIntValue(int iValue);
	int			DecodeIntValue(WCHAR *wszValue);
	void		ReleaseDOMElement(MSXML2::IXMLDOMElement **ppDOMElement);
	void		ReleaseNode(MSXML2::IXMLDOMNode **ppNode);
	void		ReleaseNodeList(MSXML2::IXMLDOMNodeList **ppNodeList);
	void		ReleaseNamedNodeMap(MSXML2::IXMLDOMNamedNodeMap **ppNamedNodeMap);
}

#endif