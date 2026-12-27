# K includes Base, whose hook extends K with Added: Added's method_added runs
# for the def the String makes.
module Added
  def method_added(name) = puts("added #{name}")
end

module Base
  def self.included(base) = base.extend(Added)
end

class K
  include Base
  class_eval "def one = 1"
end

p K.new.one
