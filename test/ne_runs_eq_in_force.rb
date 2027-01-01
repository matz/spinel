# spinel: share
# Where the program defines `==` again, `a != b` runs the one in force when it
# is called, as `a == b` does: from outside the class, from a method of it and
# from a `super`, whatever each of them answers, through a subclass that has
# its own or takes Comparable's, beside a receiver that is nil, and through a
# module that a Set subclass includes.
def ne(a, b) = a != b
class Base
  def differs(o) = self != o
  def ==(o) = false
end
class Own < Base
  def ==(o) = true
end
class Ordered < Base
  include Comparable
  def <=>(o) = 0
end
class Found
  def differs(o) = self != o
  def ==(o) = nil
end
class Sorted < Found
  include Comparable
  def <=>(o) = 1
end
class Blank
  def passed(o) = ne(self, o)
  def ==(o) = nil
end
class Kept < Blank
  def ==(o) = 1
end
class Plain
  def ==(o) = false
  def !=(o) = super
end
class Up
  def ==(o) = false
  def !=(o) = super
end
class Down < Up
  def ==(o) = :same
end
module Loose
  def ==(o) = false
end
class Bag < Set
  include Loose
end
base, own, ordered = Base.new, Own.new, Ordered.new
found, sorted, blank, kept = Found.new, Sorted.new, Blank.new, Kept.new
plain, up, down, bag = Plain.new, Up.new, Down.new, Bag.new([1])
ask = lambda do
  p [base != own, own != base], [base, own, ordered].map { |x| x.differs(base) }
  p found != sorted, [found, sorted].map { |x| x.differs(found) }
  p ne(nil, blank), [blank, kept].map { |x| x.passed(blank) }
  p plain != up, [up != down, down != up], [up, down].map { |x| x != up }, bag != bag
end
ask.call
class Base
  def ==(o) = true
end
class Own
  def ==(o) = false
end
class Found
  def ==(o) = 1
end
class Kept
  def ==(o) = nil
end
class Plain
  def ==(o) = true
end
class Up
  def ==(o) = true
end
class Down
  def ==(o) = o.equal?(self)
end
class Bag
  def ==(o) = true
end
puts "again"
ask.call
maybe_ord = ARGV.length > 0 ? nil : ordered
p maybe_ord != base
class Plain
  undef ==
end
begin
  p plain != up
rescue NoMethodError => e
  puts e.message.sub(/0x\h+/, "X")
end
