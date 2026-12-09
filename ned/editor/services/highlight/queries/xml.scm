(STag (Name) @tag)
(ETag (Name) @tag)
(EmptyElemTag (Name) @tag)

(Attribute (Name) @attribute)
(AttValue) @string

(Comment) @comment
(EntityRef) @constant
(CharRef) @constant

"xml" @keyword
["version" "encoding" "standalone"] @property
(EncName) @string
(VersionNum) @number

(PI (PITarget) @keyword)
(XmlModelPI "xml-model" @keyword)
(StyleSheetPI "xml-stylesheet" @keyword)
(PseudoAtt (Name) @property)
(PseudoAttValue) @string

(doctypedecl "DOCTYPE" @keyword (Name) @type)
["PUBLIC" "SYSTEM"] @keyword
(SystemLiteral) @string
(PubidLiteral) @string

(CDStart) @punctuation.delimiter
(CData) @string
["<" ">" "</" "/>" "<?" "?>" "<!" "]]>"] @punctuation.delimiter
"=" @operator
