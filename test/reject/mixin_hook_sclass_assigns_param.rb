# spinel: reject-unsupported: a mixin hook that assigns to its parameter, for an include or prepend in a `class << self` body
# `base` is read as the singleton class in the copied hook, also in its blocks;
# a hook that assigns to it would need one variable the blocks share.
module Writes
  def self.included(base)
    base.define_method(:origin) { base = 7; base }
  end
end
class C
  class << self
    include Writes
  end
end
p C.origin
