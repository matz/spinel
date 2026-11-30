# Enumerator ops: chained each_with_index, +, next_values/peek_values, product
# (#2487, #2481, #2482, #2484)
e = [10, 20].each.each_with_index
e.each { |x, i| p [x, i] }            # 2487
a = [1, 2].each; b = [3, 4].each
p((a + b).to_a)                        # 2481
c = [1, 2].each
p(c.next_values)                       # 2482
p(c.peek_values)
p(Enumerator.product([1, 2], [3, 4]).to_a)          # 2484
p(Enumerator.product([1, 2], [3], [4, 5]).to_a)     # 2484 (3 args)

# One Array argument, several arguments, no arguments, and one nil.
values = Enumerator.new do |y|
  y << [1, :array]
  y.yield(2, :pair)
  y.yield
  y << nil
end
p values.next_values
peeked = values.peek_values
p peeked
peeked[0] = :changed
p values.next_values
p values.next_values
p values.next_values

p [[1, :nested]].each.next_values
p({a: 1}.each.next_values)
p({a: 1}.each_pair.next_values)
p [:a].each_with_index.next_values
p [1, 2].chunk { |x| 0 }.next_values

# Hash's selection methods yield two arguments. Its Enumerable methods
# get the one Array yielded by each.
selected = {a: 1}.select
p selected.peek_values
p selected.next_values
p({a: 1}.filter.next_values)
p({a: 1}.reject.next_values)
p({a: 1}.map.next_values)
boxed_hash = [{a: 1}, :other]
p boxed_hash[0].select.next_values
p boxed_hash[0].filter.peek_values
p boxed_hash[0].reject.next_values
p boxed_hash[0].map.next_values

# A Yielder called through a Proc keeps the yield arguments and returns feed.
via_proc = Enumerator.new do |y|
  y.to_proc.call(1, 2)
  y.to_proc.call
end
p via_proc.peek_values
p via_proc.next_values
p via_proc.next_values
via_proc.feed(:fed)
begin
  via_proc.next
rescue StopIteration => error
  p error.result
end
# A collected packed step is one element of the Array's own Enumerator.
p via_proc.to_a.each.next_values
zero = Enumerator.new { |y| y.yield }
p [zero.next].each.next_values
zero.rewind
p Enumerator.new { |y| y << zero.next }.next_values

# A scalar reader constructs a fresh Array from a multi-argument step. A
# subsequent single-argument yield preserves the identity of that Array.
packed = Enumerator.new { |y| y.yield(1, 2) }
first_peek = packed.peek
first_peek << :changed
p packed.peek
p packed.next_values
item = packed.to_a[0]
relayed = Enumerator.new do |y|
  boxed_yielder = [y, :other]
  boxed_yielder[0] << item
end
p relayed.peek_values
read_item = relayed.next
read_item << :same
p item

def relay_array_value(item)
  relayed = Enumerator.new do |y|
    boxed_yielder = [y, :other]
    boxed_yielder[0] << item
  end
  value = relayed.next
  value << :same
  item
end

p relay_array_value(packed.with_index.next[0])
p relay_array_value(packed.each_slice(1).next[0])
p relay_array_value(packed.lazy.first)
p relay_array_value(packed.find { true })
boxed_enum = [packed, :other]
p relay_array_value(boxed_enum[0].find { true })
p relay_array_value(boxed_enum[0].take_while { true }[0])

boxed_values = [values, :other]
p boxed_values[0].map { |*args| args }

class EnumItemMethod
  def __enum_item(a, b) = [a, a, b]
  def run = __enum_item(1, 2)
end
p EnumItemMethod.new.run

begin
  [1].chain([2]).peek_values
rescue NoMethodError => error
  p error.name
end
begin
  Enumerator.product([1], [2]).next_values
rescue NoMethodError => error
  p error.name
end
