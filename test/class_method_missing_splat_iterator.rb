# inject(*a) { }, map(*a) { } and the like on a value that may be a class with a method_missing of its own: an Array keeps
# its method, and the class's hook takes the name, Kernel's private select too.
class Obj
  def self.method_missing(n, *a, &b) = [:mm, n, a, b&.call(1, 2)]
end
class Holder
  def initialize(v) = @v = v
  def sum(*a) = @v.inject(*a) { |x, y| x.succ + y }
  def pick(*a) = @v.select(*a) { |x| x.odd? }
  def safe(*a) = @v&.map(*a) { |x| x }
  def each(*a) = @v.each(*a) { |x| x }
end
[[1, 2], Obj, 1..3, {a: 1}].each do |v|
  h = Holder.new(v)
  p((h.sum(3) rescue [$!.class, $!.message]))
  p((h.pick rescue [$!.class, $!.message]))
  p((h.pick(1) rescue [$!.class, $!.message]))
  p((h.safe rescue [$!.class, $!.message]))
  p((h.each rescue [$!.class, $!.message]))
  p((h.each(2) rescue [$!.class, $!.message]))
end
class Quiet; end
def tell
  p yield
rescue NoMethodError, ArgumentError => e
  puts "#{e.class}: #{e.message}"
end
def do_sort_by(v, *a) = v.sort_by(*a) { |x| -x }
tell { do_sort_by([1, 2]) }
tell { do_sort_by(Obj, 3) }
tell { do_sort_by(Obj) }
def do_group_by(v, *a) = v.group_by(*a) { |x| x.odd? }
tell { do_group_by([1, 2]) }
tell { do_group_by(Obj, 3) }
tell { do_group_by(Obj) }
def do_flat_map(v, *a) = v.flat_map(*a) { |x| [x, x] }
tell { do_flat_map([1, 2]) }
tell { do_flat_map(Obj, 3) }
tell { do_flat_map(Obj) }
def do_partition(v, *a) = v.partition(*a) { |x| x > 1 }
tell { do_partition([1, 2]) }
tell { do_partition(Obj, 3) }
tell { do_partition(Obj) }
def do_each_with_index(v, *a) = v.each_with_index(*a) { |x, i| x }
tell { do_each_with_index([1, 2]) }
tell { do_each_with_index(Obj, 3) }
tell { do_each_with_index(Obj) }
def do_take(v, *a) = v.take(*a)
tell { do_take([1, 2], 1) }
tell { do_take(Obj, 3) }
def do_drop(v, *a) = v.drop(*a)
tell { do_drop([1, 2], 1) }
tell { do_drop(Obj, 3) }
def choose(v) = v.select { |x| x > 1 }
tell { choose([1, 2]) }
tell { choose(Obj) }
tell { choose(Quiet) }
