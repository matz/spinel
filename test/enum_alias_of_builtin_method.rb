# An alias of a builtin Enumerable method, written in a reopened Enumerable, on the receivers that reach it.
module Enumerable
  alias collect2 map
  alias pick select
  alias fold inject
  alias with_i each_with_index
  alias back reverse_each
  alias has? include?
  alias keep_min min
end
module Enumerable
  alias collect3 collect2
  alias pairs zip
end

class Bag
  include Enumerable
  def initialize(*a) = @a = a
  def each(&b)
    @a.each(&b)
    self
  end
  def doubled = collect2 { |x| x * 2 }
end
class SubBag < Bag; end

def show
  r = yield
  p(r.is_a?(Enumerator) ? [:enum, r.to_a] : r)
rescue NoMethodError => e
  puts e.message
end

bag = Bag.new(3, 1, 2)
show { bag.collect2 { |x| x + 1 } }
show { bag.collect2 }
show { bag.collect2(&:to_s) }
show { bag.collect3 { |x| -x } }
show { bag.doubled }
show { SubBag.new(4).pick { |x| x > 3 } }
show { bag.fold(:+) }
show { bag.fold(10) { |a, b| a + b } }
show { bag.with_i { |x, i| p [x, i] }.class }
show { bag.back { |x| p x }.class }
show { bag.has?(2) }
show { bag.keep_min }
show { bag.pairs([4, 5, 6]) }
show { [1, 2].collect2 { |x| x + 1 } }
show { [1, 2].collect2 }
show { [3, 4].send(:collect2) { |x| x * x } }
show { (1..3).collect2 { |x| x * 2 } }
show { { a: 1 }.collect2 { |k, v| [k, v] } }
show { [5, 6].each.collect2 { |x| x } }

[bag, [7, 8], 1..2, 5].each do |v|
  puts v.class
  begin
    p v.collect2 { |x| x }
  rescue NoMethodError => e
    puts e.message[/'[^']*'/]
  end
end
