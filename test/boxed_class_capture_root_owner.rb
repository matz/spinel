# The class value selects its singleton method's owner, or the owner
# of the inherited method that answered when the Method was made.
class OwnMarker
  def self.marker = :own
end
class Plain; end
class Object
  def marker = :root
end

[OwnMarker, Plain, String].each do |k|
  m = k.method(:marker)
  p m.owner, m.call
end

module Kernel
  def kernel_origin = 4
end
p method(:kernel_origin).owner
