# A block method of Enumerable on a Struct among other values, where a class of the program has a method of the name
def t(n)
  puts "#{n}: #{yield.inspect}"
rescue => e
  puts "#{n}: #{e.class} #{e.message}"
end
S = Struct.new(:a, :b)
One = Struct.new(:a)
class Named
  def sum(z = 0) = block_given? ? yield(z) : "sum"
  def uniq = block_given? ? yield(1) : "uniq"
  def min(n = 0) = block_given? ? yield(n, 1) : "min"
  def max(n = 0) = block_given? ? yield(n, 1) : "max"
  def each_entry(*a) = yield(1)
  def reverse_each(*a) = yield(1)
end
Own = Struct.new(:a, :b) do
  def each
    yield 7
    yield 7
  end
end
class Un < Struct.new(:a)
  undef uniq
end
Mem = Struct.new(:sum)
[S.new(4, 5), One.new(3), Named.new, Own.new(1, 2), Un.new(1), Mem.new(9), [1], S.new(0.1, 1e16), S.new("b", "a"), S.new(1, nil)].each_with_index do |e, i|
  t("#{i} sum") { e.sum { |x| x } }
  t("#{i} sum0") { e.sum }
  t("#{i} sum1") { e.sum(1) { |x| x } }
  t("#{i} sum2") { e.sum(1) }
  t("#{i} sum3") { e.sum(0.5) { |x| x * 2 } }
  t("#{i} uniq") { n = 0; [e.uniq { |x| n += 1; 1 }, n] }
  t("#{i} uniq0") { e.uniq }
  t("#{i} min") { e.min { |a, b| b <=> a } }
  t("#{i} max") { e.max { |a, b| b <=> a } }
  t("#{i} min1") { e.min(1) { |a, b| b <=> a } }
  t("#{i} max0") { e.max }
  t("#{i} each_entry") { o = []; r = e.each_entry { |x| o << x }; [r.equal?(e), o] }
  t("#{i} reverse_each") { o = []; r = e.reverse_each { |x| o << x }; [r.equal?(e), o] }
  t("#{i} break") { e.sum { |x| break x } }
end
