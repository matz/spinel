# spinel: not-cruby -- CRuby runs Enumerable's map for the alias; Spinel raises NotImplementedError where the program defines the old name for the class
# The alias of a builtin Enumerable method, called on a class with its own method of the old name.
module Enumerable
  alias collect2 map
end
class Own
  include Enumerable
  def each = yield(1)
  def map = :own
end
p Own.new.map
begin
  p Own.new.collect2 { |x| x + 1 }
rescue NotImplementedError => e
  puts e.message
end
p [1, 2].collect2 { |x| x + 1 }

# A later def of the old name in Enumerable: the alias keeps the builtin.
module Enumerable
  alias keep_select select
end
module Enumerable
  def select = :mine
end
class Bag
  include Enumerable
  def each = yield(1)
end
p Bag.new.select
begin
  p Bag.new.keep_select { |x| x == 1 }
rescue NotImplementedError => e
  puts e.message
end
