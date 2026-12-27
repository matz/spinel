# An alias in Object gives nil the comparison too, so a String that is nil
# keeps it.
module Order
  def before?(o) = true
end
class Object
  include Order
  alias < before?
  alias_method :<=, :before?
end
class A; attr_accessor :s; end
A.new.s = "s"
o = A.new
p o.s < "a", o.s <= "a"
begin
  o.s >= "a"
rescue NoMethodError => e
  p e.message
end
