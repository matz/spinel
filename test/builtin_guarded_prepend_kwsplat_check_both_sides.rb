# A builtin `new` whose initialize chain a later prepend chooses at run time:
# before `Array.prepend(Sized)` the reopened empty initialize runs; after it
# the prepended forward binds keywords and raises for unknown keys.
class Array
  def initialize(*) = nil
end
module Sized
  def initialize(*a, size: 1) = super
end
def mk(h) = Array.new(2, **h)
p mk({extra: 1})
Array.prepend(Sized)
p((mk({extra: 1}) rescue $!.message))
