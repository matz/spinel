# String#encode with the xml: option, which escapes the markup characters,
# with a destination and without one
p "<a>".encode("UTF-8", xml: :text)
p "<a href=\"x\">&".encode(xml: :text)
p "<a href=\"x\">&".encode(xml: :attr)
p "é<\u3042>".encode("US-ASCII", xml: :text)
p "it's".encode(xml: :attr), "it's".encode(xml: :text)
p "".encode(xml: :attr)
p "a\0b&".encode(xml: :attr)
p "\xFF<".b.encode(xml: :text)
p "\u{1f340}".encode("ASCII-8BIT", xml: :attr)
p "a\n<b>\n".encode("UTF-8", xml: :text, crlf_newline: true)
s = +"<&>"
same = s.encode!(xml: :attr)
p s, same.equal?(s)
