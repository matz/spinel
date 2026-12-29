# A block call on a boxed value whose class may be a reopened String, Integer or nil: the reopened method runs
# with the block, and an Array, a Hash or a Range keeps its own walk.
def nm(s) = s + ""
def t(l)
  r = yield
  puts "#{l} #{r.inspect}"
rescue NotImplementedError, StandardError => e
  puts "#{l} #{e.class}: #{e.message}"
end
class String
  def each; yield 1; yield 2; self; end
end
def gen(v)
  v.each { |x| yield x }
end
[[1, 2], "s"].each { |v| t("y") { r = []; gen(v) { |x| r << x }; r } }
[[1, 2], "s"].each { |v| t("b") { v.each { |x| break x * 10 } } }
class String; def each; yield 1; yield 2; self; end; end
xs = ["ab", [3, 4], {a: 1}, 5..6]
xs.each { |v| t("e") { r = []; v.each { |x| r << x }; r } }
class NilClass; def each; self; end; end
[[3, 4], nil, {a: 1}, 5..6].each { |v| t("n") { r = []; v.each { |x| r << x }; r } }
class Integer; def each; yield self; self; end; def select; [yield(1)]; end; end
def go(v) = v.each { |x| p x }
go([1, 2]); go(5); go({b: 1})
[[1, 2], 5].each { |v| t("s") { v.select { |x| x > 1 } } }
