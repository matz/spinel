# the runtime asks an object for a conversion that is a method of its singleton class
class Plain; end
def with(name, value, base = Object.new) = base.tap { |o| o.define_singleton_method(name) { value } }
def t = p((yield rescue [$!.class, $!.message.gsub(/0x\h+/, "")]))
path = __FILE__
[Object.new, Plain.new].each do |base|
  o = with(:to_path, path, base)
  t { [File.exist?(o), File.basename(o), File.stat(o).file?, File.expand_path(o) == File.expand_path(path), File.join("a", File.basename(o))] }
end
[Object.new, Plain.new].each do |base|
  o = with(:to_int, 2, base)
  t { [[1, 2, 3][o], "ab" * o, Array.new(o, 1), [1, 2, 3].first(o), "abc"[o], [3, 4, 5].values_at(o), Integer(o)] }
end
t { File.exist?(with(:to_path, 5)) }
t { [1][with(:to_int, "x")] }
t { File.exist?(Object.new) }
t { [1][Object.new] }
# <=>, == and hash of one object
a, b = Object.new, Object.new
def a.<=>(other) = 1
def b.<=>(other) = -1
p [a, b].sort == [b, a], [a, b].min.equal?(b), [a, b].max.equal?(a)
c = Object.new
def c.==(other) = other == 5
p [c].include?(5), [c].index(5), [c] == [5], [c].count(5)
d, e = Object.new, Object.new
[d, e].each { |o| def o.hash = 1; def o.eql?(other) = true }
p({ d => 1 }[e], [d, e].uniq.size)
m = Module.new { def to_path = "/" }
p File.directory?(Object.new.extend(m))
o = Object.new
class << o
  private def to_path = "/"
end
p File.directory?(o)
s = with(:to_s, "text")
p "#{s}", [s].join("-"), "%s" % s
# the answer of <=> counts by its sign
[2**100, 0.5, Rational(1, 2), 7].each do |big|
  x, y = Object.new, Object.new
  x.define_singleton_method(:<=>) { |_| big }
  y.define_singleton_method(:<=>) { |_| -big }
  p [x, y].sort == [y, x], [x, y].min.equal?(y), [x, y].minmax == [y, x], [1, 2].sort_by { |i| i == 1 ? x : y }
end
z = Object.new
def z.<=>(other) = "text"
p(([z, z.dup].sort rescue $!.class), ([z, Object.new].max rescue $!.class))
