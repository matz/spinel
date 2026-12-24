# A numeric entity of a binary String is unescaped only where it names an
# ASCII character, and the result stays binary.
require "cgi"
[
  "&#xe9;&#127;&#128;".b,
  "\xC3\xA9&#xe9;&#65;".b,
  "&#x41;&lt;\xff".b,
  "&amp;".b,
  "plain".b,
  "é&#xe9;&#127;&#128;",
  "&#x10fffe;",
  "&#x10ffff;&#1114111;&#x110000;",
].each do |s|
  r = CGI.unescapeHTML(s)
  p r, r.encoding
end
