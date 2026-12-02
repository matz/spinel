# A method whose value is a Hash on one branch and, on the other, a call the
# dispatch answers with a raise (no class of the boxed receiver has to_enum):
# the raise stands in a Hash-typed return, behind the blank-slate guard that a
# BasicObject subclass in the program puts around Object's names on a boxed
# receiver.
class Blank < BasicObject
  def go = 1
end
module Enumerable
  def index_by
    if block_given?
      result = {}
      each { |e| result[yield(e)] = e }
      result
    else
      to_enum(:index_by) { size if respond_to?(:size) }
    end
  end
end
class Bag
  include Enumerable
  def initialize(a) = @a = a
  def each(&b) = @a.each(&b)
end
class Sack
  include Enumerable
  def initialize(a) = @a = a
  def each(&b) = @a.each(&b)
end
x = [Bag.new([1, 2]), Sack.new([3, 4])].sample
h = x.index_by { |e| e.to_s }
puts h.size
puts Blank.new.go
