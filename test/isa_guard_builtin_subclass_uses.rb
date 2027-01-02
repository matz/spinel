# The other uses of a value a class guard holds for: its class, its ivars, handing it on.
class Tag < String
  def size = 99
  def to_s = "own to_s"
  def inspect = "own inspect"
  def ==(o) = o == 1
  def extra = :extra
  def hash = 7
  def to_str = "own to_str"
end
class Sub < Tag; def empty? = :sub; end
class Plain < String; end
class Ar < Array
  def size = 98
  def to_s = "ar to_s"
  def inspect = "ar inspect"
  def ==(o) = o == 1
  def length = 55
  def extra = :ex
end
def t = (yield rescue $!.class)
def out(v) = v.size
def cls(v) = v.class
def a1(x) = x.is_a?(String) ? out(x) : 0
def a2(x) = x.is_a?(String) ? cls(x) : 0
def a3(x) = x.is_a?(String) ? x.class : 0
def a4(x) = x.is_a?(String) ? x : 0
def a5(x) = x.is_a?(String) ? "#{x}" : 0
def a6(x) = x.is_a?(String) ? [x, 1].first.size : 0
def a7(x) = x.is_a?(String) ? x == 1 : 0
def a8(x) = x.is_a?(String) ? t { x.extra } : 0
def a9(x) = x.is_a?(String) ? x.inspect : 0
def a10(x) = x.is_a?(String) ? x.send(:size) : 0
def a11(x) = x.is_a?(String) ? x.is_a?(Tag) : 0
def a12(x) = x.is_a?(String) ? x.instance_of?(String) : 0
def a13(x) = x.is_a?(String) ? x.dup.size : 0
def a14(x) = x.is_a?(String) ? t { x.respond_to?(:extra) } : 0
def a15(x) = x.is_a?(String) ? x.then { |q| q.size } : 0
def a16(x) = x.is_a?(String) ? x.empty? : 0
def a17(x) = x.is_a?(String) ? x.method(:size).call : 0
def a18(x); if x.is_a?(String); y = x; y.size; else 0; end; end
def a19(x) = x.is_a?(String) ? { k: x }[:k].size : 0
def a20(x) = x.is_a?(String) ? x != 1 : 0
def a21(x) = x.is_a?(String) ? x.freeze.size : 0
def a22(x) = x.is_a?(String) ? (case x when Tag then :tag else :other end) : 0
def a23(x) = x.is_a?(String) ? 1 == x : 0
def a24(x) = x.is_a?(String) ? x&.size : 0
def a25(x) = x.is_a?(String) ? x.public_send(:size) : 0
def a26(x) = x.is_a?(String) ? x.itself.size : 0
def a27(x) = x.is_a?(String) ? x.instance_variables : 0
def a28(x) = x.is_a?(String) ? x.hash == 7 : 0
def a29(x); return 0 unless x.is_a?(String); $g = x; $g.size; end
def b1(x) = x.is_a?(Array) ? x.class : 0
def b2(x) = x.is_a?(Array) ? out(x) : 0
def b3(x) = x.is_a?(Array) ? "#{x}" : 0
def b4(x) = x.is_a?(Array) ? x.inspect : 0
def b5(x) = x.is_a?(Array) ? x == 1 : 0
def b6(x) = x.is_a?(Array) ? x != 1 : 0
def b7(x) = x.is_a?(Array) ? x.length : 0
def b8(x) = x.is_a?(Array) ? t { x.extra } : 0
def b9(x) = x.is_a?(Array) ? x.count : 0
def b10(x) = x.is_a?(Array) ? x.dup.size : 0
def b11(x) = x.is_a?(Array) ? x.reverse.size : 0
def b12(x) = x.is_a?(Array) ? x&.size : 0
def b13(x) = x.is_a?(Array) ? x.to_s : 0
[Tag.new("ab"), Sub.new("q"), Plain.new("pl"), "abc", 5].each do |v|
  puts "-- #{v.class}"
  p a1(v), a2(v), a3(v), a4(v).class, a5(v), a6(v), a7(v), a8(v), a9(v), a10(v)
  p a11(v), a12(v), a13(v), a14(v), a15(v), a16(v), a17(v), a18(v), a19(v), a20(v)
  p a21(v), a22(v), a23(v), a24(v), a25(v), a26(v), a27(v), a28(v)
  p a29(v)
end
[Ar.new([1, 2]), [1, 2, 3], 5].each do |v|
  puts "-- #{v.class}"
  p b1(v), b2(v), b3(v), b4(v), b5(v), b6(v), b7(v), b8(v), b9(v), b10(v), b11(v), b12(v), b13(v)
end
