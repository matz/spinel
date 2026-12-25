# The encoding argument of the form encoders, and use__charset_ of
# decode_www_form.
require "uri"
p URI.encode_www_form({ a: 1, b: "é x" }, Encoding::UTF_8)
p URI.encode_www_form({ a: ["あ", nil] }, "UTF-8")
p URI.encode_www_form_component("a b/é", Encoding::UTF_8)
p URI.encode_www_form_component("あ é", Encoding::US_ASCII)
p URI.encode_www_form_component("a\xffb", "UTF-8")
p URI.encode_www_form_component("a\xffb", Encoding::BINARY)
p URI.encode_www_form_component("a\xffb".b, "UTF-8")
p URI.encode_uri_component("a é", Encoding::UTF_8)
p URI.encode_www_form_component(5, "UTF-8")
p URI.decode_www_form("a=1", use__charset_: true)
p URI.decode_www_form("a=%E3%81%82&_charset_=utf-8&b=x+y", use__charset_: true)
p URI.decode_www_form("_charset_=none&a=1", use__charset_: true)
p URI.decode_www_form("x&_charset_=utf-8", use__charset_: true, isindex: true)
