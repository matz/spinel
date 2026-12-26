# A hook that calls attr_accessor on its base, for an include under a
# condition: refused.
module M
  def self.included(base)
    base.attr_accessor :x
  end
end
class K
  include M if ARGV.any?
end
p K.method_defined?(:x)
