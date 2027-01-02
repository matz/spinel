# spinel: int64
# A Symbol's block sends the values a splat yields after the first as
# arguments, and has no receiver where nothing is yielded.
def splat(*x) = yield(*x)
def call(*x, &b) = b.call(*x)
def hand(*x, &b) = splat(*x, &b)
def bare = yield
def either(a) = a ? yield : yield(7)
def pair = yield(5, [1])
def try(name)
  puts "#{name}: #{yield.inspect}"
rescue StandardError => e
  puts "#{name}: #{e.class}: #{e.message}"
end

class Item
  def rest(*x) = x
  def one(x) = [:one, x]
  def none = :none
  def +(other) = [:plus, other]
  def method_missing(n, *a) = n == :missing ? [n, a] : super
  def respond_to_missing?(n, all = false) = n == :missing
end

one = :one
[[], [Item.new], [Item.new, 5], [Item.new, 5, 6], [Item.new, 1, 2, 3, 4, 5, 6, 7], [Item.new, *1..9]].each do |a|
  try("rest") { splat(*a, &:rest) }
  try("one") { call(*a, &:one) }
  try("none") { hand(*a, &:none) }
  try("held") { splat(*a, &one) }
  try("missing") { splat(*a, &:missing) }
end
try("bare") { bare(&:to_s) }
try("either value") { either(false, &:to_s) }
try("either none") { either(true, &:to_s) }
try("plus") { splat(3, 4, &:+) }
try("own plus") { splat(Item.new, 1, &:+) }
try("plus alone") { splat(Item.new, &:+) }
try("plus nine") { splat(Item.new, *1..9, &:+) }
try("plus ten") { splat(*1..10, &:+) }
try("is_a?") { splat(Item.new, Item, &:is_a?) }
try("singleton_methods") { splat(Item.new, &:singleton_methods) }
try("extend") { splat(Item.new, &:extend) }
def fixed_or_splat(*values)
  if values.size > 2 then yield(*values) else yield(values[0], values[1]) end
end
try("step") { fixed_or_splat(1..9, 3, &:step) }
try("scrub") { fixed_or_splat("h\xff", "?", &:scrub) }
try("to_a") { fixed_or_splat(1..3, 2, &:to_a) }
try("const_get") { fixed_or_splat(Object, :String, &:const_get) }
try("to_enum") { splat({ a: 1 }, :each, &:to_enum) }
try("inspect") { splat(5, 2, &:inspect) }
try("to_s") { splat(5, 2, &:to_s) }
try("eql? alone") { splat(Item.new, &:eql?) }
try("split") { splat("a-b", "-", &:split) }
try("size") { splat("abc", &:size) }
# Integer#inspect takes the base, as its to_s does
try("pair") { pair(&:inspect) }
try("base") { [5.inspect(2), (2**70).inspect(16), 255.inspect] }
