require "cgi"

p CGI.escapeHTML("plain text")
p CGI.escapeHTML("あ<hello & 'world' \"!\">い")
p CGI.unescapeHTML("plain text")
p CGI.unescapeHTML("あ&lt;hello &amp; &#39;world&#39; &quot;!&quot;&apos;&gt;い")
p CGI.unescapeHTML("&#00000000065;")
p CGI.unescapeHTML("&#x00000000041;")
p CGI.unescapeHTML("&#X00000000061;")
p CGI.unescapeHTML("&#00000012354;")
p CGI.unescapeHTML("あ&#x1f600;")
p CGI.unescapeHTML("あ&#12354;い")
p CGI.unescapeHTML("&#000&amp;")
p CGI.unescapeHTML("&#999999999; &unknown; & &#; &#x; a & b")
p CGI.unescapeHTML("&#0;").bytes
p CGI.escapeHTML("plain").frozen?
p CGI.unescapeHTML("plain").frozen?

p CGI.escapeHTML("")
p CGI.escapeHTML("").frozen?
p CGI.escapeHTML("&\"<>'")
p CGI.escapeHTML("\xFF<a>\xFE".b)
p CGI.escapeHTML("\xFF<a>\xFE".b).encoding == Encoding::BINARY
p CGI.escapeHTML("\xFFplain\xFE".b).encoding == Encoding::BINARY
p CGI.escapeHTML("a\0b<c>\0d").bytes
p CGI.escapeHTML("a\0b\0d").bytes
frozen_s = "plain <text>".freeze
p CGI.escapeHTML(frozen_s), CGI.escapeHTML(frozen_s).frozen?
p CGI.escapeHTML("plain frozen".freeze).frozen?
# boundary lengths around the 16-byte block scan
[15, 16, 17, 31, 32, 33].each do |n|
  s = "a" * n
  p CGI.escapeHTML(s) == s
  p CGI.escapeHTML(s + "<") == s + "&lt;"
  p CGI.escapeHTML("<" + s) == "&lt;" + s
end
