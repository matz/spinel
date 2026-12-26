# A hook that gives a local the base after another object, then calls a
# definer on it, may define a method in the base. Under an include in a
# block that may not run, it is refused.
module Tracked
  def self.included(base)
    r = Object.new
    r = base
    r.alias_method(:hi2, :hi)
  end
end

class Box
  def hi = 1
  [1, 2].each { |i| include Tracked if i == 5 }
end
p Box.method_defined?(:hi2)
