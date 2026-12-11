# spinel: gc-stress
# An Array or Hash comparison holds both sides across the allocations an
# element's own ==, <=>, eql? or #hash makes (a Hash keyed by Arrays walks a
# snapshot of its keys). A new Array passed straight in (from inject,
# filter_map, a method's return) was held only by the call expression, and
# under SPINEL_GC_STRESS a collection mid-comparison freed it.
class P
  attr_reader :v
  def initialize(v) = @v = v
  def ==(o) = [v].map(&:to_s).join == [o.v].map(&:to_s).join
  def <=>(o) = [v].map(&:to_s).join <=> [o.v].map(&:to_s).join
  def hash = [v.to_s].join.hash
  def eql?(o) = self == o
end
x = [{[1] => 1}, 1]
h = {[1] => x}
def mk = [{[1] => 1}, 1].inject([]) { |m, e| m + [e] }
def fm = [{[1] => 1}, 1].filter_map { |e| e }
y = [P.new(1), [P.new(2)]]
def pm = [P.new(1), [P.new(2)]].filter_map { |e| e }
r = Hash.new(0)
20.times do
  r[:eq] += 1 if x == mk
  r[:ne] += 1 unless mk != x
  r[:eql] += 1 if x.eql?(mk)
  r[:include] += 1 if [x, 2].include?(fm)
  r[:index] += 1 if [2, x].index(fm) == 1
  r[:rindex] += 1 if [x, 2].rindex(fm) == 0
  r[:count] += 1 if [x, x].count(fm) == 2
  r[:assoc] += 1 if [[x, 1]].assoc(fm)
  r[:hash_eq] += 1 if h == {[1] => mk}
  r[:user_eq] += 1 if y == pm
  r[:user_cmp] += 1 if (y <=> pm) == 0
  r[:user_hash] += 1 if y.hash == pm.hash
  r[:user_include] += 1 if [y].include?(pm)
end
p r
