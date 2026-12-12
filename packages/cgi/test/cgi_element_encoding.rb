# escapeElement / unescapeElement (CRuby's pattern, by name list or Array,
# any case), an unescape's encoding argument, and the implicit String
# conversion of its argument.
require "cgi"
p CGI.escapeElement('<BR><A HREF="url"></A>', "A", "IMG")
p CGI.escapeElement('<br><a href="url"></a>', ["A", "IMG"])
p CGI.escapeElement('<BR><A HREF="url"></A>')
p CGI.unescapeElement('&lt;BR&gt;&lt;A HREF=&quot;url&quot;&gt;&lt;/A&gt;', "a", "img")
p CGI.escape_element("<img src=x><b>", "img"), CGI.unescape_element("&lt;b&gt;", "b")
s = CGI.unescapeURIComponent("".b, "UTF-8")
p s, s.encoding
s = CGI.unescape("%E3%81%82+x", Encoding::BINARY)
p s, s.encoding
p CGI.unescapeURIComponent("%E3%81%82").encoding
begin
  CGI.unescapeURIComponent("ABC", "ISO-JOKE-1")
rescue ArgumentError => e
  p e.message
end
begin
  CGI.unescapeURIComponent(nil)
rescue TypeError => e
  p e.message
end
o = Object.new
def o.to_str = "a%20b"
p CGI.unescapeURIComponent(o)
