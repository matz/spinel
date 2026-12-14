# A module included into both Object and Delegator (ActiveSupport's Tryable),
# whose method calls public_send on self
require "delegate"
module Tryable
  def try(*args, &b) = public_send(*args, &b)
end
class Object; include Tryable; end
class Delegator; include Tryable; end
d = SimpleDelegator.new("abc")
p d.try(:upcase), "x".try(:size)
