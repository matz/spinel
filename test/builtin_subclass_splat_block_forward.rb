# In a class under Array, Hash or String, a bare call of the builtin's method
# with a splat, and with the method's block, is the call on self with as many
# arguments as the splat holds.
class Table < Hash
  def ewi(*a, &b) = each_with_index(*a, &b)
  def slices(*a, &b) = each_slice(*a, &b)
  def grouped(*a, &b) = group_by(*a, &b)
  def split(*a, &b) = partition(*a, &b)
  def flat(*a, &b) = flat_map(*a, &b)
  def pick(*a, &b) = filter_map(*a, &b)
  def heads(*a, &b) = take_while(*a, &b)
  def pairs(*a, &b) = zip(*a, &b)
  def many(*a, &b) = count(*a, &b)
end
t = Table.new
t[:x] = 1
t[:y] = 2
t.ewi { |(k, v), i| p [k, v, i] }
p t.ewi, t.slices(1)
t.slices(1) { |s| p s }
p t.grouped { |k, v| v.odd? }, t.split { |k, v| v > 1 }, t.flat { |k, v| [v, v] }
p t.pick { |k, v| k if v > 1 }, t.heads { |k, v| v < 2 }, t.pairs([5, 6])
p t.many, t.many([:x, 1]), t.many { |k, v| v > 1 }

class Row < Array
  def many(*a, &b) = count(*a, &b)
  def total(*a) = count(*a)
  def at_most(*a, &b) = take_while(*a, &b)
  def fold(*a, &b) = inject(*a, &b)
  def where(*a, &b) = index(*a, &b)
  def once(*a, &b) = uniq(*a, &b)
  def one(*a) = rand(*a).class
end
r = Row.new([3, 1, 2, 1])
p r.many, r.many(1), r.many { |x| x > 1 }, r.total, r.total(1)
p r.at_most { |x| x > 2 }, r.fold(10) { |s, x| s + x }, r.fold { |s, x| s * x }, r.fold(:+)
p r.where(2), r.where { |x| x < 3 }, r.once { |x| x.odd? }, r.one(3)
begin
  r.once(1)
rescue ArgumentError => e
  puts e.message
end

class Name < String
  def swap(*a, &b) = gsub(*a, &b)
  def chars_of(*a, &b) = each_char(*a, &b)
  def mid(*a) = center(*a)
end
n = Name.new("hello")
p n.swap("l", "L"), n.swap("l") { |c| c + "!" }, n.mid(9, "*"), n.mid(7)
n.chars_of { |c| print c, "." }
puts

# A def of the program answers its own name.
class Own < Array
  def count(*a) = [:own, a]
  def many(*a) = count(*a)
end
p Own.new([1]).many(3), Own.new([1]).many

# So does one of a class of no builtin's: the splat goes to it as it is.
class Plain
  def index(*a, k: 0, &b) = [a, k, b ? b.call : nil]
  def fetch(a, *r) = [a, r]
  def delete(*a) = a
  def via_index(*x, **o, &b) = index(*x, **o, &b)
  def via_fetch(*x) = fetch(*x)
  def via_delete(x) = self.delete(*x)
end
class Below < Plain
  def delete(*a) = [:below, a]
end
o = Plain.new
p o.via_index, o.via_index(1, k: 2) { 3 }, o.via_fetch(1), o.via_fetch(1, 2, 3)
p o.via_delete([]), o.via_delete([1, 2]), o.via_delete(nil), Below.new.via_delete([])
