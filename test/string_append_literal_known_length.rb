# A literal appended to a String buffer: bytes, encoding, ASCII-only answer
# and the errors are those of String#<< and #concat.
out = +""
out << "<ul>\n"
%w[a b].each { |x| out << "  <li>" << x << "</li>\n" }
out << "</ul>"
out.concat("!")
p out, out.encoding, out.ascii_only?, out.length

u = +"x"
u << "日本"
u << ""
p u, u.length, u.ascii_only?

b = "\xff".b
b << "abc"
p b, b.encoding
b << ""
p b.encoding
begin
  b << "é"
rescue Encoding::CompatibilityError => e
  p e.class, e.message
end
p b

e = "".b
e << "é"
p e.encoding, e.bytesize

f = "lit".dup.freeze
begin
  f << "x"
rescue FrozenError => e
  p e.class, e.message
end
begin
  f.concat("y")
rescue FrozenError => e
  p e.class, e.message
end

class Page
  def initialize; @buf = +""; end
  def render(n)
    n.times { |i| @buf << "<p>" << i.to_s << "</p>" }
    @buf
  end
end
p Page.new.render(3)

def gsub_lit(s) = s.gsub(/o/) { "0" }
p gsub_lit("foo boo")

v = [+"poly", 1].first
v.concat("-cat")
p v
