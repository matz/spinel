# A callable that may be nil, passed with & to an iterator of a receiver
# whose type is known only at run time: nil takes the blockless form.

class Bag
  def initialize(items) = @items = items
  def map(&b) = b ? @items.map { |x| b.call(x) } : :bag_map_without_block
  def each(&b) = @items.each(&b)
end

def pick(kind)
  case kind
  when :ary then [3, 1, 2]
  when :hash then { a: 1, b: 2 }
  when :range then (1..3)
  when :bag then Bag.new([5, 6])
  else "abc"
  end
end

def show(v)
  if v.is_a?(Enumerator)
    puts "enum #{v.to_a.inspect}"
  else
    puts v.inspect
  end
end

def chosen(flag, pr) = flag ? pr : nil

def with_default(v, b = nil)
  v.map(&b)
end

a = pick(:ary)
h = pick(:hash)
r = pick(:range)
inc = proc { |x| x + 1 }
odd = proc { |x| x.odd? }

[false, true].each do |given|
  f = given ? inc : nil
  q = given ? odd : nil
  puts "given: #{given}"
  show(a.map(&f))
  show(a.collect(&f))
  show(r.map(&f))
  show(a.select(&q))
  show(a.filter(&q))
  show(a.find_all(&q))
  show(a.reject(&q))
  show(a.find(&q))
  show(a.detect(&q))
  show(a.find_index(&q))
  show(a.min_by(&f))
  show(a.max_by(&f))
  show(a.count(&q))
  show(a.sum(&f))
  show(a.any?(&q))
  show(a.all?(&q))
  show(a.none?(&q))
  show(a.uniq(&q))
  show(a.each(&f))
  show(a.reverse_each(&f))
  show(a.each_entry(&f))
  show(a.min(&f)) unless given
  show(a.max(&f)) unless given
  show(with_default(a, f))
end

# a boxed callable may hold nil whatever stored it
[false, true].each do |given|
  f = chosen(given, inc)
  show(a.map(&f))
  show(a.collect(&f))
  show(r.map(&f))
  show(h.each_value(&f))
end

# a Hash in the box
pair = nil
show(h.map(&pair))
pair = proc { |k, v| "#{k}=#{v}" }
show(h.map(&pair))
vals = nil
show(h.each_value(&vals))
show(h.each_key(&vals))
show(h.transform_values(&vals))
vals = proc { |v| v * 10 }
show(h.transform_values(&vals))

# a statement, whose value is dropped
seen = []
none = nil
a.each(&none)
a.map(&none)
note = proc { |x| seen << x }
a.each(&note)
p seen

# the callable is read once, ahead of the receiver
log = []
late = nil
src = proc { log << :recv; a }
show(src.call.map(&late))
late = inc
show(src.call.map(&late))
p log

# a class of the program that answers the name takes the callable as it is
b = pick(:bag)
g = nil
show(b.map(&g))
g = inc
show(b.map(&g))

# a value with no such method raises for the method, with or without one
s = pick(:str)
n = nil
begin
  s.map(&n)
rescue NoMethodError => e
  puts e.message
end

# a boxed false is no nil: the kept call raises for it, as CRuby's does
def maybe_false(flag, pr) = flag ? pr : false
nf = maybe_false(false, inc)
begin
  a.map(&nf)
rescue TypeError => e
  puts e.message
end
nf = maybe_false(true, inc)
show(a.map(&nf))
