# spinel: reject-unsupported: a mixin hook that assigns to its parameter, for an include or prepend in a `class << self` body
# the receiver of a def runs in the hook's scope, so its write to `base` counts
module Probe
  def self.included(base)
    def (base = Object).probe = :probe
    p base
  end
end
class C
  class << self
    include Probe
  end
end
p Object.probe
