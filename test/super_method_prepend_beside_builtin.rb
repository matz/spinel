# A prepended module's method whose super is the class's own method, in a
# String subclass: super_method names the class's method, ahead of String's.
module Loud
  def upcase = "LOUD"
end
class SB < String
  def upcase = "SB"
  prepend Loud
end
m = SB.new("a").method(:upcase)
p m.call
p m.super_method.call
p m.super_method.owner
