# String#scan's block with a rest parameter: it is handed one match, a String or a row of groups
"cruel world".scan(/\w+/) { |*w| p w }
"ab".scan("a") { |*w| p w }
"abcd".scan(/(.)(.)/) { |*w| p w }
"ab".scan(/(.)/) { |*w| p w }
"ab".scan(/./) { |x, *w| p x, w }
"abc".scan(/(.)(.)(.)/) { |x, *w| p x, w }
"abc".scan(/(.)(.)(.)/) { |*x, y| p x, y }
"abc".scan(/(.)(.)(.)/) { |x, *, y| p x, y }
"abc".scan(/(.)(.)(.)/) { |*| p $1 }
r = /(.)(.)/
"ab".scan(r) { |*w| p w }
def each_match(s) = s.scan(/(.)(.)/) { |*w| p w }
p each_match("ab")
each_match([1, "cd"][1])
a = []
"cruel world".scan(/\w+/) { |*w| a << w }
p a
a = "xyz".scan(/./) { |*w| next if w == ["y"]; puts w.first }
p a
"ab".scan(/./) { |*w| p $~[0], w; break }
