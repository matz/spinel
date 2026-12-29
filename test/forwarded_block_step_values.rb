# A block passed on with & to a receiver known only at run time takes every
# value a step yields (each_with_index and each.with_index yield two, a
# generator any number), as the block written there does. The forwarded block
# kept the first value alone.
def each_f(t, &b) = t.each(&b)
def map_f(t, &b) = t.map(&b)
def flat_map_f(t, &b) = t.flat_map(&b)
def filter_map_f(t, &b) = t.filter_map(&b)
def count_f(t, &b) = t.count(&b)
def take_while_f(t, &b) = t.take_while(&b)
def find_index_f(t, &b) = t.find_index(&b)
def any_f(t, &b) = t.any?(&b)
def all_f(t, &b) = t.all?(&b)
def none_f(t, &b) = t.none?(&b)
def one_f(t, &b) = t.one?(&b)
def each_a(t, &) = t.each(&)
def map_a(t, &) = t.map(&)
def any_a(t, &) = t.any?(&)
def each_twice(t, &b) = each_f(t, &b)
def map_twice(t, &) = map_a(t, &)

GEN = Enumerator.new { |y| y.yield(1, 2); y.yield; y << 5; y << [6, 7]; :done }
RECVS = [
  ["array", [1, 3]],
  ["nested", [[1, 2], [3, 4]]],
  ["with_index", [1, 3].each_with_index],
  ["each.with_index", [1, 3].each.with_index(1)],
  ["generator", GEN],
  ["hash", { 1 => 2, 3 => 4 }],
  ["range", (1..2)],
]

def show(name)
  log = []
  r = begin
    yield log
  rescue ArgumentError => e
    e.message
  end
  r = r.class if r.is_a?(Enumerator)
  puts "  #{name}: #{log.inspect} -> #{r.inspect}"
end

RECVS.each do |label, r|
  puts label
  show("each |x|") { |l| each_f(r) { |x| l << x } && nil }
  show("each |x, y|") { |l| each_f(r) { |x, y| l << [x, y] } && nil }
  show("each |*a|") { |l| each_f(r) { |*a| l << a } && nil }
  show("each |x, *a|") { |l| each_f(r) { |x, *a| l << [x, a] } && nil }
  show("each |x, y = 9|") { |l| each_f(r) { |x, y = 9| l << [x, y] } && nil }
  show("each |(x, y), z|") { |l| each_f(r) { |(x, y), z| l << [x, y, z] } && nil }
  show("each _1, _2") { |l| each_f(r) { l << [_1, _2] } && nil }
  show("each it") { |l| each_f(r) { l << it } && nil }
  show("each break") { |l| each_f(r) { |x, y| l << x; break [x, y] } }
  show("each next") { |l| each_f(r) { |x, y| next if x == 1; l << [x, y] } && nil }
  show("each & |x, y|") { |l| each_a(r) { |x, y| l << [x, y] } && nil }
  show("each twice") { |l| each_twice(r) { |x, y| l << [x, y] } && nil }
  show("map |x|") { map_f(r) { |x| x } }
  show("map |x, y|") { map_f(r) { |x, y| [x, y] } }
  show("map |*a|") { map_f(r) { |*a| a } }
  show("map |x, y = 9|") { map_f(r) { |x, y = 9| [x, y] } }
  show("map next") { map_f(r) { |x, y| next y if x == 1; x } }
  show("map break") { map_f(r) { |*a| break a } }
  show("map twice") { map_twice(r) { |x, y| [x, y] } }
  show("flat_map") { flat_map_f(r) { |x, y| [x, y] } }
  show("filter_map") { filter_map_f(r) { |x, y| y } }
  show("count") { count_f(r) { |x, y| y } }
  show("take_while") { |l| take_while_f(r) { |x, y| l << [x, y]; y } }
  show("find_index") { |l| find_index_f(r) { |x, y| l << [x, y]; x == 3 } }
  show("any?") { |l| any_f(r) { |x, y| l << [x, y]; false } }
  show("any? &") { |l| any_a(r) { |*a| l << a; false } }
  show("all?") { |l| all_f(r) { |x, y| l << [x, y]; true } }
  show("none?") { |l| none_f(r) { |x, y| l << [x, y]; false } }
  show("one?") { |l| one_f(r) { |x, y| l << [x, y]; x == 3 } }
  # a Proc keeps the block's rules, a lambda counts what it is given
  pr = proc { |x, y| [x, y] }
  one = ->(x) { x }
  rest = ->(*a) { a }
  show("map proc") { map_f(r, &pr) }
  show("map lambda |x|") { map_f(r, &one) }
  show("map lambda |*a|") { map_f(r, &rest) }
  show("each lambda |x|") { |l| each_f(r, &->(x) { l << x }) && nil }
  show("each lambda |*a|") { |l| each_f(r, &->(*a) { l << a }) && nil }
end

# a generator's own each: the same rules for a Proc written elsewhere
puts "generator each"
show("|x, y = 9|") { |l| GEN.each(&proc { |x, y = 9| l << [x, y] }) }
show("lambda |x|") { |l| GEN.each(&->(x) { l << x }) }
# the block's value goes back to the step
back = Enumerator.new { |y| p y.yield(1, 2); p y.yield; p y.yield(3); :over }
[back, [7]].each { |t| p(each_f(t) { |x, y| [y, x] }) }
