# spinel: reject-unsupported: a mixin hook that assigns to its parameter ahead of its super
# The super of an append_features hook mixes the module into the value its
# parameter holds; written before the super, that value may be no includer,
# and the hook left as it is would not run its body at all.
module Feature
  def self.append_features(base)
    puts "hook #{base}"
    base = nil if ARGV.size > 99
    super
  end
  def hi = :hi
end
class A
  include Feature
end
p A.new.hi
