# Operators that a script gives a compiled class, asked by the methods of a
# collection (include?, sort, max, sum): the script's method answers, as for a
# direct call. The compiled classes are under String, Array and Hash, and one
# is a plain class (test/kernel/app.rb).

def t(l)
  r = begin; yield; rescue Exception => e; "#{e.class}: #{e.message[0, 90]}"; end
  puts "#{l} #{r.inspect}"
end
w1, w2 = FxKernel.rows, FxKernel.rows
w1.unshift(1)
w2.unshift(2)
t("before") { [w1 == w2, [w1].include?(w2), [w1].index(w2), [w1] == [w2]] }
class FxKernel::Rows
  def ==(o) = true
end
t("direct") { w1 == w2 }
t("include?") { [w1].include?(w2) }
t("index") { [w1].index(w2) }
t("array ==") { [w1] == [w2] }
t("delete") { [w1].delete(w2).equal?(w1) || [w1].tap { |a| a.delete(w2) }.empty? }
class FxKernel::Rows
  def <=>(o) = o[0] <=> self[0]
end
t("spaceship") { w1 <=> w2 }
t("sort") { [w1, w2].sort.map(&:first) }
t("min") { [w1, w2].min.first }
o1, o2 = FxKernel.opts, FxKernel.opts
o1[:a] = 1
o2[:a] = 2
class FxKernel::Opts
  def <=>(o) = o[:a] <=> self[:a]
  def ==(o) = false
end
t("opts sort") { [o1, o2].sort.map { |o| o[:a] } }
t("opts include?") { [o1.dup].include?(o1) }
t("opts max") { [o1, o2].max[:a] }
s1, s2 = FxKernel.word, FxKernel.word
s2 << "z"
class FxKernel::Word
  def <=>(o) = o.size <=> size
  def ==(o) = true
end
t("word sort") { [s1, s2].sort.map(&:to_s) }
t("word include?") { [s1].include?(s2) }
plain = FxKernel.word
t("group") { [s1, plain].uniq.size }
t("rows +") { (w1 + w2).size }
class FxKernel::Rows
  def +(o) = :plus
  def coerce(o) = [o, 1]
end
t("rows sum") { [w1, w2].inject(:+) }
t("rows sum0") { [w2].sum(w1) }
t("kernel word") { FxKernel.word?(s1) }
# one object with a method of its own
e1, e2 = FxKernel.word, FxKernel.word
def e1.==(o) = :mine
t("singleton") { [[e1].include?(1), [e2].include?(1)] }
c1, c2 = FxKernel::Counter.new("a"), FxKernel::Counter.new("b")
t("plain before") { [[c1].include?(c2), [c1].include?(c1)] }
class FxKernel::Counter
  def ==(o) = true
  def <=>(o) = o.name <=> name
end
t("plain") { [[c1].include?(c2), [c1, c2].sort.map(&:name), [c1, c2].min.name] }
