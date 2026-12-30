# A block passed on with a splat, beside a class's own inject(*r): the builtin takes no argument with a block.
class Bag
  def inject(*r) = [:bag, r]
  def reduce(*r, &b) = [:own, r, b ? b.call(1, 2) : nil]
end
def fold(t, *a, &b) = t.inject(*a, &b)
def fold2(t, *a, &b) = t.reduce(*a, &b)
def anon(t, *, &) = t.inject(*, &)
def lit(t, *a) = t.inject(*a) { |x, y| x + y }
def sent(t, m, *a, &b) = t.public_send(m, *a, &b)
def try
  p yield
rescue ArgumentError, NoMethodError => e
  puts "#{e.class}: #{e.message}"
end
[Bag.new, [3, 4], [], ["a", "b"], 1..4, [7, 8].each, { a: 1, b: 2 }].each do |t|
  try { fold(t) { |x, y| [x, y] } }
  try { fold(t, 10) { |x, y| [x, y] } }
  try { fold(t, 1, 2, 3) { |x, y| x } }
  try { fold(t) }
  try { fold(t, 1, 2, 3) }
  try { fold2(t) { |x, y| [x, y] } }
  try { fold2(t) }
  try { anon(t) { |x, y| [y, x] } }
  try { anon(t) }
  try { sent(t, :inject) { |x, y| [x, y] } }
  try { sent(t, :reduce) }
end
[Bag.new, [3, 4], 1..4].each { |t| try { lit(t) }; try { lit(t, 10) } }
[Bag.new, [3, 4], 1..4].each { |t| try { fold(t, :+) }; try { fold(t, 2, :*) } }
[Bag.new, 5].each { |t| try { fold(t) { |x, y| x } } }
