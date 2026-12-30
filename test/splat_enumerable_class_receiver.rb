# A splat passed on to a name some class defines with a rest parameter, where the receiver is an instance of
# another class that includes Enumerable: Enumerable's method, at each count of arguments.
class Bag
  def first(*r) = [:bag, r]
  def take(*r) = [:bag, r]
  def min(*r) = [:bag, r]
  def sum(*r) = [:bag, r]
  def inject(*r) = [:bag, r]
end
class Steps
  include Enumerable
  def each
    yield 5
    yield 6
    yield 7
  end
end
class Sub < Steps; end
module Walk
  include Enumerable
end
class ViaModule
  include Walk
  def each
    yield 3
    yield 1
  end
end
class Endless
  include Enumerable
  def each
    i = 0
    loop { yield i += 1 }
  end
end
class Without
  include Enumerable
  def each
    yield 1
  end
  undef_method :first
  undef_method :take
  undef_method :min
  undef_method :sum
  undef_method :inject
end
class Plain
  def each
    yield 1
  end
end
def try
  p yield
rescue ArgumentError, NoMethodError => e
  puts "#{e.class}: #{e.message}"
end
def go_first(t, *a) = t.first(*a)
def go_take(t, *a) = t.take(*a)
def go_min(t, *a) = t.min(*a)
def go_sum(t, *a) = t.sum(*a)
def go_inject(t, *a, &b) = t.inject(*a, &b)
[Bag.new, [5, 6], Steps.new, Sub.new, ViaModule.new, Without.new, Plain.new].each do |t|
  try { go_first(t) }
  try { go_first(t, 2) }
  try { go_first(t, 1, 2) }
  try { go_take(t, 1) }
  try { go_take(t) }
  try { go_min(t) }
  try { go_min(t, 2) }
  try { go_sum(t) }
  try { go_sum(t, 10) }
  try { go_inject(t, :+) }
  try { go_inject(t, 10) { |x, y| x + y } }
end
p go_first(Endless.new), go_first(Endless.new, 2), go_take(Endless.new, 3)
