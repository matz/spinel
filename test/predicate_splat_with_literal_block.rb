# A predicate given a splat and a block written there: an empty splat raised
# NoMethodError, "undefined method 'any?' for an instance of Array".
def try = (p yield rescue puts("#{$!.class}: #{$!.message}"))
def a(t, *a) = t.any?(*a) { |x| x == 2 }
def b(t, *a) = t.all?(*a) { |x| x == 2 }
def d(t, *a) = t.none?(*a) { |x, y| y == 2 }
def e(t, *a) = t.one?(*a) { |x| yield x }
def f(t, *a) = t.any?(*a) { |x| break :out if x == 2; false }
def g(t, *a) = t.any?(*a) { |x| return :ret if x == 2; false }
gen = Enumerator.new { |y| puts "gen 1"; y << 1; puts "gen 2"; y << 2; puts "gen 3"; y << 3 }
[[1, 2], { a: 2 }, 1..3, [2, 2].each, gen, 5].each do |t|
  try { a(t) }
  try { b(t) }
  try { d(t) }
  try { e(t) { |x| x == 2 } }
  try { f(t) }
  try { g(t) }
  try { a(t, Integer) }
  try { a(t, 1, 2) } unless t.is_a?(Enumerator)
end
