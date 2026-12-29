# Operators of a compiled class under String, Array or Hash (and of a plain
# one, test/kernel/app.rb). A script does not define one on the class itself
# (docs/design.md, section 5.1), or on one object of it. In a class of the
# script under the compiled class it does, and the methods of a collection
# (include?, sort, max, sum) ask the script's method, as a direct call does.
# CRuby takes each definition, so the answer is in the .expected file; the
# answers of the script's classes in it are those of CRuby.

def t(l)
  r = begin; yield; rescue Exception => e; "#{e.class}: #{e.message}"; end
  puts "#{l} #{r.inspect}"
end
t("Rows ==") { class FxKernel::Rows; def ==(o) = true; end }
t("Rows <=>") { class FxKernel::Rows; def <=>(o) = o[0] <=> self[0]; end }
t("Rows +") { class FxKernel::Rows; def +(o) = :plus; end }
t("Rows coerce") { class FxKernel::Rows; def coerce(o) = [o, 1]; end }
t("Opts <=>") { class FxKernel::Opts; def <=>(o) = o[:a] <=> self[:a]; end }
t("Opts ==") { class FxKernel::Opts; def ==(o) = false; end }
t("Word <=>") { class FxKernel::Word; def <=>(o) = o.size <=> size; end }
t("Word ==") { class FxKernel::Word; def ==(o) = true; end }
t("Counter ==") { class FxKernel::Counter; def ==(o) = true; end }
t("Counter <=>") { class FxKernel::Counter; def <=>(o) = o.name <=> name; end }
e1 = FxKernel.word
t("one object") { def e1.==(o) = :mine }

# the compiled classes answer as before
w1, w2 = FxKernel.rows, FxKernel.rows
w1.unshift(1)
w2.unshift(2)
t("before") { [w1 == w2, [w1].include?(w2), [w1].index(w2), [w1] == [w2], [w2, w1].min.first] }
t("rows +") { (w1 + w2).size }
c1, c2 = FxKernel::Counter.new("a"), FxKernel::Counter.new("b")
t("plain") { [[c1].include?(c2), [c1].include?(c1)] }
t("kernel word") { FxKernel.word?(e1) }

# classes of the script under them
class MyRows < FxKernel::Rows
  def ==(o) = true
  def <=>(o) = o[0] <=> self[0]
end
class MyOpts < FxKernel::Opts
  def ==(o) = false
  def <=>(o) = o[:a] <=> self[:a]
end
class MyWord < FxKernel::Word
  def initialize(s) = replace(s)
  def ==(o) = true
  def <=>(o) = o.size <=> size
end
m1, m2 = MyRows.new, MyRows.new
m1 << 1
m2 << 2
t("direct") { [m1 == m2, m1 <=> m2] }
t("include?") { [[m1].include?(m2), [m1].index(m2), [m1] == [m2]] }
t("delete") do
  a = [m1]
  r = a.delete(m2)
  [r.equal?(m1), a.size]
end
t("sort") { [[m1, m2].sort.map(&:first), [m1, m2].min.first] }
class MyRows
  def +(o) = :plus
  def coerce(o) = [o, 1]
end
t("rows sum") { [[m1, m2].inject(:+), [m2].sum(m1)] }
o1, o2 = MyOpts.new, MyOpts.new
o1[:a] = 1
o2[:a] = 2
t("opts") { [[o1, o2].sort.map { |o| o[:a] }, [o1.dup].include?(o1), [o1, o2].max[:a]] }
s1, s2 = MyWord.new("a"), MyWord.new("bcd")
t("word") { [[s1, s2].sort.map(&:size), [s1].include?(s2)] }
def s1.==(o) = :mine
t("singleton") { [s1 == 1, [s1].include?(1)] }
