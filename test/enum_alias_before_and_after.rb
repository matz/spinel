# A call that runs before the alias of a builtin Enumerable method finds no method, and one after it runs the builtin.
class Bag
  include Enumerable
  def each = yield(1)
end
begin
  Bag.new.collect2 { |x| x }
rescue NoMethodError => e
  puts e.message
end
module Enumerable
  alias collect2 map
end
p Bag.new.collect2 { |x| x + 1 }
