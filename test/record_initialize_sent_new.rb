# What send(:initialize) takes on a Data that defines none, and that new, also of a class in a variable, is as in any other program.
def t(n)
  puts "#{n}: #{yield.inspect}"
rescue => e
  puts "#{n}: #{e.class}: #{e.message}"
end
D = Data.define(:a)
t(1) { d = D.allocate; d.send(:initialize, { a: 1 }); d }
t(2) { d = D.allocate; d.send(:initialize, a: 1); d }
t(3) { d = D.allocate; d.send(:initialize, { "a" => 1 }); d }
t(4) { d = D.allocate; d.send(:initialize, 1); d }
t(5) { d = D.allocate; d.send(:initialize); d }
t(6) { d = D.allocate; d.send(:initialize, a: 1, b: 2); d }
t(7) { d = D.allocate; d.send(:initialize, { a: 1, b: 2 }); d }
t(8) { d = D.allocate; d.send(:initialize, 1, 2); d }
t(9) { d = D.allocate; h = { a: 5 }; d.send(:initialize, h); d }
t(10) { d = D.allocate; h = { a: 5 }; d.send(:initialize, **h); d }
M = Data.define(:a, :b)
t(11) { M.new(1, 2) }
t(12) { M.new(1, 2, 3) }
t(13) { M.new(1) }
t(14) { M.new(a: 1, b: 2) }
t(15) { x = [1, 2, 3]; M.new(*x) }
t(16) { M[1, 2, 3] }
t(17) { M.new({ a: 1, b: 2 }) }
t(18) { M.new }
t(19) { M.allocate.send(:initialize, 1, 2, 3); nil }
t(110) { k = M; k.new(1, 2, 3) }
class Base < Data.define(:l, :r)
  def sum = l + r
end
S = Struct.new(:x, :y)
class Plain
  def initialize(a, b) = (@a = a; @b = b)
  def inspect = "plain #{@a} #{@b}"
end
[M, Base, S, Plain].each do |k|
  t("#{k} 2") { k.new(3, 4) }
  t("#{k} splat") { x = [5, 6]; k.new(*x) }
  t("#{k} 3") { k.new(1, 2, 3) }
end
[M, Base].each do |k|
  t("#{k} kw") { k.new(a: 3, b: 4) }
  t("#{k} 1") { k.new(3) }
  t("#{k} []") { k[3, 4] }
  t("#{k} h") { h = { l: 1, r: 2 }; k.new(**h) }
end
p [[1, 2], [3, 4]].map { |a| M.new(*a) }
t("with") { M.new(1, 2).with(b: 5) }
t("sub") { Base.new(1, 2).sum }
def mk(k, *a) = k.new(*a)
t("mk") { mk(M, 1, 2) }
t("mk3") { mk(Base, 1, 2, 3) }
t("m") { [1, 2].each_slice(2).map { |a, b| M.method(:new).call(a, b) } }
