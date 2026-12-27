# A StringScanner reads the String it was given, not a copy of it: a change to
# that String shows in the scanner, and #<< and #concat append to it.
require "strscan"
def t(n) = p([n, yield])
def sh(s)
  t(:pos) { s.pos }
  t(:matched) { s.matched }
  t(:msize) { s.matched_size }
  t(:pre) { s.pre_match }
  t(:post) { s.post_match }
  t(:aref) { s[0] }
  t(:aref1) { s[1] }
  t(:rest) { s.rest }
  t(:rsize) { s.rest_size }
  t(:eos) { s.eos? }
  t(:peek) { s.peek(2) }
  t(:peek_byte) { s.peek_byte }
  t(:caps) { s.captures }
  t(:charpos) { s.charpos }
  t(:inspect) { s.inspect }
end
x = +"hello world"
s = StringScanner.new(x)
s.scan(/hello (w)o/)
x.replace("hel")
sh s
t(1) { s.scan(/x/) }
t(2) { s.getch }
t(3) { s.get_byte }
t(4) { s.scan_byte }
t(5) { s.check(//) }
t(6) { s.scan_until(//) }
t(7) { s.pos }
s.pos = 2
sh s
x = +"hello world"
s = StringScanner.new(x)
s.scan(/h(el)lo/)
x.replace("HELLO WORLD, LONGER")
sh s
x << "!!"
t(8) { s.rest }
t(9) { s.string.equal?(x) }
s << "abc"
t(10) { x }
s.concat("d")
t(11) { [x, s.string] }
x.clear
t(12) { s.eos? }
x << "new"
s.reset
t(13) { s.scan(/\w+/) }
y = +"other"
s.string = y
y << "s"
t(14) { s.scan(/\w+/) }
t(15) { s.dup.string.equal?(y) }
begin
  StringScanner.new("lit".freeze) << "x"
rescue => e
  p e.class, e.message
end
z = +"héllo wörld"
s = StringScanner.new(z)
s.scan(/h.l/)
t(16) { s.charpos }
z.insert(0, "é")
t(17) { [s.pos, s.charpos, s.rest] }
s = StringScanner.new(z, fixed_anchor: true)
z << "x"
t(18) { s.scan(/.*/) }
boxed = [z, 1].first
s = StringScanner.new(boxed)
boxed << "Y"
t(19) { s.scan(/.*/) }
class Sub < StringScanner
  def initialize(s) = super(s)
end
w = +"ab"
s = Sub.new(w)
w << "cd"
t(20) { s.scan(/\w+/) }

# a String that is nil, typed or boxed
def nil_str(a) = a.empty? ? nil : +"x"
def try_nil
  yield
rescue TypeError => e
  puts e.message
end
s = StringScanner.new("ab")
try_nil { s.string = nil }
try_nil { s.string = nil_str([]) }
try_nil { [s, 1].first.string = nil_str([]) }
try_nil { StringScanner.new(nil_str([])) }
try_nil { StringScanner.new(nil_str([]), fixed_anchor: true) }
p s.string, s.scan(/a/)
