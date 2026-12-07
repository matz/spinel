# String#succ of a UTF-8 String with no ASCII alphanumeric steps each
# character to the next character of its length, as CRuby's str_succ does:
# "\x7F" wraps to "\x00" and carries a "\x01", bytes that are no character
# are passed over, and U+10FFFF wraps to U+10000 with the carry.
def id(x) = x
id(1)
p id("\x7F").succ
p "\x7F".succ
x = id("\x7F"); p Array.new(3) { x = x.succ }
p id("\xE3\x81").succ.size
p "\xE3\x81".succ
p id("\x7F").upto(id("\x7F").succ.succ).to_a
p "\u{10FFFF}".succ
p "\u{D7FF}".succ
p "߿".succ
p "é".succ
p "日本".succ
p "!~".succ
p "\x00".succ
p "".succ
p "a\x7F".succ
p "az".succ
p "zz".succ
p "\xFF".b.succ
