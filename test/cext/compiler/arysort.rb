require_relative "arysort"
a = [3, 1, 2]
p ArySort.copy(a), a
p ArySort.copy(%w[b a]), ArySort.copy([2.5, 1])
p ArySort.sort(a).equal?(a), a
p ArySort.reverse(a).equal?(a), a
p ArySort.copy(a) { |x, y| y <=> x }
p ArySort.sort(a) { |x, y| x <=> y }
p a
begin
  ArySort.copy([1, 2]) { |x, y| nil }
rescue ArgumentError => e
  p e.message
end
begin
  ArySort.copy([1, "a"])
rescue ArgumentError => e
  p e.message
end
begin
  ArySort.sort(a.freeze)
rescue FrozenError => e
  p e.class
end
begin
  ArySort.reverse(a)
rescue FrozenError => e
  p e.class
end
b = [3, 2, 1]
p ArySort.sort(b) { |x, y| b.clear; x <=> y }
p b
ints = [3, 1, 2]
p ArySort.yielded_reverse { ints }, ints
floats = [2.5, 1.0, 3.0]
p ArySort.yielded_reverse { floats }, floats
strings = %w[b c a]
p ArySort.yielded_reverse { strings }, strings
p ArySort.yielded_copy { |x, y| x ? y <=> x : ints }, ints
p ArySort.yielded_sort { |x, y| x ? x <=> y : floats }.equal?(floats), floats
p ArySort.yielded_sort { |x, y| x ? x <=> y : strings }.equal?(strings), strings
begin
  ArySort.yielded_reverse { [1].freeze }
rescue FrozenError => e
  p e.class
end
begin
  ArySort.yielded_sort { |x, y| x ? x <=> y : [1.5].freeze }
rescue FrozenError => e
  p e.class
end
# a comparison block that freezes the receiver leaves its elements
[[:c, :a, :b], [3, 1, 2], [2.5, 1.0], %w[b a]].each do |list|
  begin
    ArySort.sort(list) { |x, y| list.freeze; x <=> y }
  rescue FrozenError => e
    p e.class
  end
  p list, list.frozen?
end
class Holder
  attr_reader :list
  def initialize(list) = @list = list
end
[[5, 4, 6], [1.5, 0.5], %w[d c]].each do |list|
  holder = Holder.new(list)
  p ArySort.called_copy(holder), list
  p ArySort.called_sort(holder).equal?(list), list
end
# a comparison whose result is neither above nor below 0 keeps the order
p ArySort.copy([2, 1]) { Float::NAN }, ArySort.copy([2, 1]) { 0.0 }, ArySort.copy([2, 1]) { 0.5 }
p ArySort.sort([2.5, 1.5]) { Float::NAN }, ArySort.sort(%w[b a]) { Float::NAN }
class Sign
  def initialize(sign) = @sign = sign
  def >(other) = @sign > other
  def <(other) = @sign < other
end
p ArySort.copy([2, 1]) { Sign.new(1) }, ArySort.copy([1, 2]) { Sign.new(-1) }, ArySort.copy([2, 1]) { Sign.new(0) }
p ArySort.copy([2, 1]) { 10**30 }, ArySort.copy([2, 1]) { Rational(1, 3) }
begin
  ArySort.copy([2, 1]) { "x" }
rescue ArgumentError => e
  p e.message
end
