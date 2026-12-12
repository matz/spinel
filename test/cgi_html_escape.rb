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
