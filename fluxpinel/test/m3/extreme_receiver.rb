# min and max: which of the two elements <=> is called on. An Array asks the
# extreme so far; a literal of an Array and Enumerable ask the new element.
class Item
  attr_reader :n
  def initialize(n) = @n = n
  def <=>(o) = (print(n, "?", o.n, " "); n <=> o.n)
  def inspect = "Item#{n}"
end
class List
  include Enumerable
  def initialize(v) = @v = v
  def each(&b) = (@v.each(&b); self)
end
Triple = Struct.new(:a, :b, :c)
def t(name)
  print name, ": "
  r = yield
  print "=> ", r.inspect, "\n"
end
a, b, c = Item.new(2), Item.new(1), Item.new(3)
v = [a, b, c]
t("literal") { [a, b, c].min }
t("literal max") { [a, b, c].max }
t("parentheses") { ([a, b, c]).min }
t("splat") { [a, *v].max }
t("safe navigation") { [a, b, c]&.min }
t("send") { [a, b, c].send(:min) }
t("array") { v.min }
t("array max") { v.max }
t("enumerator") { v.each.min }
t("enumerator max") { v.each.max }
t("lazy") { v.lazy.map { |x| x }.max }
t("list") { List.new(v).min }
t("list max") { List.new(v).max }
t("struct") { Triple.new(a, b, c).min }
t("chain") { (v.each + [b]).min }
t("count") { [a, b, c].min(2) }
t("block") { [a, b, c].min { |x, y| x.n <=> y.n } }
t("one") { [a].max }
t("none") { [].min }
d = Item.new(3)
t("minmax enumerator") { v.each.minmax }
t("minmax list") { List.new([a, b, c, d, b]).minmax }
t("minmax equal") { List.new([c, d]).minmax }
t("minmax struct") { Triple.new(a, b, c).minmax }
t("minmax one") { List.new([a]).minmax }
t("minmax none") { List.new([]).minmax }

# no order between 1 and 3, a pair that minmax of Enumerable does not ask
class Part < Item
  def <=>(o) = [n, o.n] == [1, 3] ? nil : n <=> o.n
end
t("minmax part") { List.new([1, 2, 3].map { |x| Part.new(x) }).minmax }

# Array and Range make the pair of minmax from min and max, in an order the C
# compiler of CRuby picks, so these rows show the answer alone. No order from
# a greater one to a lesser: an Array asks the extreme so far.
class Rising < Item
  def <=>(o) = n > o.n ? nil : n <=> o.n
end
up = [1, 2, 3].map { |x| Rising.new(x) }
t("minmax array") { up.minmax }

# a Range of objects: no order from 1 to 2, which the max of a Range without
# its end does not ask
class Step < Item
  def <=>(o) = [n, o.n] == [1, 2] ? nil : n <=> o.n
  def succ = Step.new(n + 1)
end
open_end, closed = Step.new(1)...Step.new(4), Step.new(1)..Step.new(3)
t("range max") { open_end.max }
t("range min") { open_end.min }
t("range minmax") { open_end.minmax }
t("closed max") { closed.max }
t("closed min") { closed.min }
t("closed minmax") { closed.minmax }
t("range min count") { open_end.min(2) }
t("closed count") { [closed.min(2), closed.max(2), closed.max(5), closed.max(0)] }
class Plain < Item
  def <=>(o) = n <=> o.n
  def succ = Plain.new(n + 1)
end
{ "open" => Plain.new(1)...Plain.new(4), "closed" => Plain.new(1)..Plain.new(3), "empty" => Plain.new(3)..Plain.new(1) }.each do |k, r|
  t("#{k} count") { [r.min(2), r.max(2)] }
  t("#{k} block") { [r.min { |x, y| y.n <=> x.n }, r.max { |x, y| y.n <=> x.n }, r.minmax { |x, y| y.n <=> x.n }] }
  t("#{k} count block") { [r.min(2) { |x, y| y.n <=> x.n }, r.max(2) { |x, y| y.n <=> x.n }] }
  t("#{k} minmax") { r.minmax }
end

class Bad
  def <=>(_) = raise("no order")
end
begin
  [Bad.new, Bad.new].min
rescue RuntimeError => e
  puts e.backtrace_locations.map(&:label).first(2)
end
