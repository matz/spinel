# The substrings of a binary String, yielded or returned, keep its encoding.
def enc(x)
  case x
  when Array then x.map { |y| enc(y) }.uniq
  when String then x.encoding.to_s
  else x.class.to_s
  end
end

b = "ab\xFFcd".b
out = []
b.each_char { |c| out << c.encoding.to_s }
p out.uniq
p enc(b.chars), enc(b.each_char.to_a)
out = []
b.each_grapheme_cluster { |c| out << c.encoding.to_s }
p out.uniq
p enc(b.grapheme_clusters)
out = []
b.scan(/./n) { |c| out << c.encoding.to_s }
p out.uniq
out = []
b.scan(/(.)(.)/n) { |x, y| out << x.encoding.to_s << y.encoding.to_s }
p out.uniq
p enc(b.scan(/./n)), enc(b.scan(/(.)(.)/n))
out = []
b.gsub(/[ac]/n) { |m| out << m.encoding.to_s; m }
p out.uniq
out = []
b.sub(/b/n) { |m| out << m.encoding.to_s; m }
p out
out = []
b.each_line { |l| out << l.encoding.to_s }
p out
out = []
"a\nb\n".b.each_line { |l| out << l.encoding.to_s }
p out
p enc(b.split("c")), enc(b.split(/c/n)), enc(b.split(""))
p enc(b.slice(1, 2)), enc(b[1]), enc(b[1..2]), enc(b[/b./n])
p enc(b.partition("c")), enc(b.rpartition("c"))
p enc(b.lines), enc(b.byteslice(1, 2))
p enc(b.match(/c/n).pre_match), enc(b.match(/(c)/n)[1]), enc(b.match(/b/n).post_match)

wide = "\xC3\xA9a".b
out = []
wide.each_char { |c| out << c.bytes }
p out
p wide.chars.map(&:bytes), wide.each_char.to_a.size
out = []
wide.scan(/./n) { |c| out << c.bytes }
p out

u = "héllo"
out = []
u.each_char { |c| out << c.encoding.to_s }
p out.uniq
p u.each_char.to_a.size
out = []
u.scan(/./) { |c| out << c.encoding.to_s }
p out.uniq
