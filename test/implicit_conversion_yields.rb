# a builtin's implicit conversion calls an object's own method with no block, one that yields too
def try(l)
  puts "#{l}: #{yield.inspect}"
rescue StandardError => e
  puts "#{l}: #{e.class}: #{e.message}"
end
class I; def to_int = (yield if block_given?; 2); end
try("Integer") { Integer(I.new) }
try("Array#[]") { [1, 2, 3][I.new] }
try("Array.new") { Array.new(I.new, 0) }
class F; def to_f = (yield if block_given?; 2.5); end
try("Float") { Float(F.new) }
class S; def to_str = (yield if block_given?; "s"); end
try("String") { "a" + S.new }
try("File.join") { File.join("a", S.new) }
class H; def to_hash = (yield if block_given?; { a: 1 }); end
def kw(**k) = k
try("**") { kw(**H.new) }
try("Hash") { Hash(H.new) }
try("merge") { { b: 2 }.merge(H.new) }
class P; def to_proc = (yield if block_given?; proc { 5 }); end
def b = yield
try("&") { b(&P.new) }
class R; def to_r = (yield if block_given?; 3r); end
try("Rational") { Rational(R.new) }
class C; def to_c = (yield if block_given?; 3i); end
try("Complex") { Complex(C.new) }
class Pa; def to_path = (yield if block_given?; "/x/s"); end
try("path") { File.basename(Pa.new) }
X = [I.new, H.new, 1]
try("boxed") { Integer(X[0]) }
try("boxed **") { kw(**X[1]) }
class Hb; def to_hash = { a: (block_given? ? yield : 1) }; end
p({ b: 2 }.merge(Hb.new))
p kw(**Hb.new)
class Ay; def to_ary = [(block_given? ? yield : 1), 2]; end
p [0] + Ay.new
a, b = Ay.new
p a, b
class Sub; def to_int = 1; end
class Sub2 < Sub; def to_int = (yield if block_given?; super + 1); end
p Integer(Sub2.new), [1, 2, 3][Sub2.new]
module Mi; def to_str = (yield if block_given?; "mi"); end
class Inc; include Mi; end
p "a" + Inc.new
class Pr
  private def to_int = (yield if block_given?; 2)
end
p [1, 2, 3][Pr.new]
class Al
  def val = (yield if block_given?; 7)
  alias to_int val
end
p Integer(Al.new)
class Both; def to_int = (yield if block_given?; 4); end
p Both.new.to_int { p :blk }
p Integer(Both.new)
p format("%d", Both.new)
p "abc" * Both.new
class Od; def to_int(x = 1, *r) = (yield if block_given?; x + 4); end
p Integer(Od.new), [0, 1, 2, 3, 4, 5, 6][Od.new]
class Rt; def to_r = block_given? ? 1r : 2r; end
p Rational(Rt.new)
p Hash(Hb.new)
