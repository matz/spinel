# Each block form of Enumerable on a class that includes it runs the block
# as #each yields, not after #each has run to its end: on an object of the
# class, and on one held in a value of more than one type (a mixed Array's
# element), for every method that walks #each with a block.
class Pair
  include Enumerable
  def each
    puts "yield 3"
    yield 3
    puts "yield 1"
    yield 1
  end
end

def show(name)
  puts "-- #{name}"
  r = yield
  puts(r.is_a?(Pair) ? "self" : r.inspect)
end

a = Pair.new
show("map") { a.map { |x| puts "block #{x}"; x * 2 } }
show("select") { a.select { |x| puts "block #{x}"; x > 1 } }
show("reject") { a.reject { |x| puts "block #{x}"; false } }
show("each_slice") { a.each_slice(1) { |x| puts "block #{x}" } }
show("each_cons") { a.each_cons(1) { |x| puts "block #{x}" } }
show("inject") { a.inject(0) { |s, x| puts "block #{x}"; s + x } }
show("inject0") { a.inject { |s, x| puts "block #{x}"; s + x } }
show("sum") { a.sum { |x| puts "block #{x}"; x } }
show("sort_by") { a.sort_by { |x| puts "block #{x}"; x } }
show("each_entry") { a.each_entry { |x| puts "block #{x}" } }
show("to_h") { a.to_h { |x| puts "block #{x}"; [x, x] } }
show("uniq") { a.uniq { |x| puts "block #{x}"; x } }
show("min_by") { a.min_by { |x| puts "block #{x}"; x } }
show("max_by") { a.max_by { |x| puts "block #{x}"; x } }
show("group_by") { a.group_by { |x| puts "block #{x}"; x } }
show("partition") { a.partition { |x| puts "block #{x}"; x > 1 } }
show("filter_map") { a.filter_map { |x| puts "block #{x}"; x } }
show("flat_map") { a.flat_map { |x| puts "block #{x}"; [x] } }
show("count") { a.count { |x| puts "block #{x}"; true } }
show("any?") { a.any? { |x| puts "block #{x}"; false } }
show("all?") { a.all? { |x| puts "block #{x}"; true } }
show("none?") { a.none? { |x| puts "block #{x}"; false } }
show("one?") { a.one? { |x| puts "block #{x}"; false } }
show("each_with_object") { a.each_with_object([]) { |x, a| puts "block #{x}"; a << x } }
show("find") { a.find { |x| puts "block #{x}"; false } }
show("find_index") { a.find_index { |x| puts "block #{x}"; false } }
show("each_with_index") { a.each_with_index { |x, j| puts "block #{x} #{j}" } }
show("min") { a.min { |a, b| puts "block #{a} #{b}"; a <=> b } }
show("max") { a.max { |a, b| puts "block #{a} #{b}"; a <=> b } }
show("minmax_by") { a.minmax_by { |x| puts "block #{x}"; x } }
show("take_while") { a.take_while { |x| puts "block #{x}"; true } }
show("drop_while") { a.drop_while { |x| puts "block #{x}"; true } }
show("filter") { a.filter { |x| puts "block #{x}"; true } }
show("collect") { a.collect { |x| puts "block #{x}"; x } }
show("collect_concat") { a.collect_concat { |x| puts "block #{x}"; [x] } }
show("reduce") { a.reduce(1) { |s, x| puts "block #{x}"; s * x } }
show("zip") { a.zip([7, 8]) { |x| puts "block #{x}" } }
show("cycle") { a.cycle(1) { |x| puts "block #{x}" } }

b = [Pair.new, 1][0]
show("map") { b.map { |x| puts "block #{x}"; x * 2 } }
show("select") { b.select { |x| puts "block #{x}"; x > 1 } }
show("reject") { b.reject { |x| puts "block #{x}"; false } }
show("each_slice") { b.each_slice(1) { |x| puts "block #{x}" } }
show("each_cons") { b.each_cons(1) { |x| puts "block #{x}" } }
show("inject") { b.inject(0) { |s, x| puts "block #{x}"; s + x } }
show("inject0") { b.inject { |s, x| puts "block #{x}"; s + x } }
show("sum") { b.sum { |x| puts "block #{x}"; x } }
show("sort_by") { b.sort_by { |x| puts "block #{x}"; x } }
show("each_entry") { b.each_entry { |x| puts "block #{x}" } }
show("to_h") { b.to_h { |x| puts "block #{x}"; [x, x] } }
show("uniq") { b.uniq { |x| puts "block #{x}"; x } }
show("min_by") { b.min_by { |x| puts "block #{x}"; x } }
show("max_by") { b.max_by { |x| puts "block #{x}"; x } }
show("group_by") { b.group_by { |x| puts "block #{x}"; x } }
show("partition") { b.partition { |x| puts "block #{x}"; x > 1 } }
show("filter_map") { b.filter_map { |x| puts "block #{x}"; x } }
show("flat_map") { b.flat_map { |x| puts "block #{x}"; [x] } }
show("count") { b.count { |x| puts "block #{x}"; true } }
show("any?") { b.any? { |x| puts "block #{x}"; false } }
show("all?") { b.all? { |x| puts "block #{x}"; true } }
show("none?") { b.none? { |x| puts "block #{x}"; false } }
show("one?") { b.one? { |x| puts "block #{x}"; false } }
show("each_with_object") { b.each_with_object([]) { |x, a| puts "block #{x}"; a << x } }
show("find") { b.find { |x| puts "block #{x}"; false } }
show("each_with_index") { b.each_with_index { |x, j| puts "block #{x} #{j}" } }
show("min") { b.min { |a, b| puts "block #{a} #{b}"; a <=> b } }
show("max") { b.max { |a, b| puts "block #{a} #{b}"; a <=> b } }
show("minmax_by") { b.minmax_by { |x| puts "block #{x}"; x } }
show("take_while") { b.take_while { |x| puts "block #{x}"; true } }
show("drop_while") { b.drop_while { |x| puts "block #{x}"; true } }
show("filter") { b.filter { |x| puts "block #{x}"; true } }
show("collect") { b.collect { |x| puts "block #{x}"; x } }
show("collect_concat") { b.collect_concat { |x| puts "block #{x}"; [x] } }
show("reduce") { b.reduce(1) { |s, x| puts "block #{x}"; s * x } }
show("cycle") { b.cycle(1) { |x| puts "block #{x}" } }

