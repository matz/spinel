# warn converts its category by to_sym, as rb_to_symbol_type does: an object's own, private or answered by method_missing
def try(l)
  puts "#{l}: #{yield.inspect}"
rescue StandardError => e
  puts "#{l}: #{e.class}: #{e.message}"
end
$stderr = $stdout
class Cat
  def initialize(s) = @s = s
  def to_sym = (puts "to_sym"; @s)
end
class Plain; end
class Raises; def to_sym = raise(ArgumentError, "no"); end
class Priv
  private def to_sym = :experimental
end
class MM
  def method_missing(n, *a) = n == :to_sym ? :experimental : super
  def respond_to_missing?(n, p = false) = n == :to_sym || super
end
Warning[:experimental] = true
Warning[:deprecated] = false
try("obj") { warn("m1", category: Cat.new(:experimental)) }
try("off") { warn("m2", category: Cat.new(:deprecated)) }
try("unknown") { warn("m3", category: Cat.new(:nope)) }
try("nil") { warn("m4", category: Cat.new(nil)) }
try("String") { warn("m5", category: Cat.new("experimental")) }
try("Integer") { warn("m6", category: Cat.new(1)) }
try("Plain") { warn("m7", category: Plain.new) }
try("raises") { warn("m8", category: Raises.new) }
try("private") { warn("m9", category: Priv.new) }
try("missing") { warn("m10", category: MM.new) }
try("two") { warn("m11", "m12", category: Cat.new(:experimental)) }
try("none") { warn(category: Cat.new(:experimental)) }
o = { category: Cat.new(:experimental) }
try("splat") { warn("m13", **o) }
try("uplevel") { warn("m14", uplevel: 0, category: Cat.new(:deprecated)) }
class Yields; def to_sym = (yield if block_given?; :experimental); end
try("yields") { warn("m16", category: Yields.new) }
class Opt; def to_sym(x = 1, *r, k: 2) = :experimental; end
try("optional") { warn("m17", category: Opt.new) }
class Req; def to_sym(x) = :experimental; end
try("required") { warn("m18", category: Req.new) }
class Late; end
l = Late.new
try("before its def") { warn("m19", category: l) }
class Late; def to_sym = :experimental; end
try("after its def") { warn("m20", category: l) }
class Reader
  attr_reader :to_sym
  def initialize(s) = @to_sym = s
end
try("reader") { warn("m21", category: Reader.new(:experimental)) }
$VERBOSE = nil
try("VERBOSE nil") { warn("m15", category: Cat.new(:experimental)) }
# (to_sym runs before $VERBOSE is read)
class Loud; def to_sym = ($VERBOSE = false; :experimental); end
try("VERBOSE set") { warn("m22", category: Loud.new) }
$VERBOSE = nil
o = { category: Loud.new }
try("VERBOSE set, **") { warn("m23", **o) }
