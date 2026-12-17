# URI's byte walks, diffed against CRuby: #query= and #fragment= copy the
# bytes they may carry a run at a time and escape the rest, the component
# encoders do the same (a space as "+" in the www-form one and as "%20" in
# the URI one, in a single pass), and #extract resumes its search where
# the last match ended instead of slicing the rest of the text off.
require "uri"

def t
  p yield
rescue URI::Error, ArgumentError, TypeError => e
  p [e.class, e.message]
end

all = (0..255).map(&:chr).join.b
t { u = URI("http://h/x"); u.query = all; u.query }
t { u = URI("http://h/x"); u.fragment = all; u.fragment }
t { u = URI("http://h/x"); u.query = "keep-runs abc=def&ghi%20jkl"; u.query }
t { u = URI("http://h/x"); u.query = "a b\"c<d>é f|g^h`i{j}"; u.query }
t { u = URI("http://h/x"); u.query = "%A\tB"; u.query }
t { u = URI("http://h/x"); u.query = "%\tzz"; u.query }
t { u = URI("http://h/x"); u.query = "tab\tand\nnewline\rhere"; u.query }
t { u = URI("http://h/x"); u.query = ""; u.query }
t { u = URI("http://h/x"); u.query = "é".b; u.query }
t { u = URI("http://h/x"); u.fragment = "a b é#x\x7f\x80".b; u.fragment }
t { u = URI("http://h/x"); u.fragment = ""; u.fragment }
t { u = URI("http://h/x"); u.fragment = "trailing space "; u.fragment }
t { u = URI("http://h/x"); u.query = "frozen query".freeze; u.query }

p URI.encode_uri_component(all)
p URI.encode_uri_component("a b+c d")
p URI.encode_uri_component("café 日本 ~!'()")
p URI.encode_uri_component("\xff\xfe broken".b)
p URI.encode_uri_component(:sym_bol)
p URI.encode_uri_component(42)
p URI.encode_uri_component(nil)
p URI.encode_uri_component("")
p URI.encode_uri_component("no-spaces-here")
p URI.encode_uri_component("   ")
p URI.encode_www_form_component("a b+c")

p URI.extract("see http://example.com/a and https://x.y/b end")
p URI.extract("あいう http://example.com/a かき https://x.y/b")
p URI.extract("http://a.example/1http://b.example/2")
p URI.extract("no uri here")
p URI.extract("")
p URI.extract("ftp://files.example/x http://web.example/y", ["https"])
p URI.extract("ftp://files.example/x http://web.example/y", %w[ftp http])
found = []
r = URI.extract("go http://example.com/a now https://x.y/b") { |u| found << u }
p [r, found]
p URI.extract("trailing http://example.com/end")
p URI::RFC2396_PARSER.extract("mail me at http://example.com/x?y=1&z=2 please")

p URI::RFC2396_PARSER.escape("a b é\x01\xff".b)
p URI::RFC2396_PARSER.escape("abc", "b")
p URI::RFC2396_PARSER.escape("a+b-c", /[+\-]/)
p URI::RFC2396_PARSER.escape("")
p URI::RFC2396_PARSER.escape("日本語")
