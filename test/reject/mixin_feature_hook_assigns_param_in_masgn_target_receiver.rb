# spinel: reject-unsupported: a mixin hook that assigns to its parameter ahead of its super
# A multiple assignment runs a target's receiver ahead of its value: the
# write of the parameter in the receiver comes before the super.
class Other
  def self.slot=(v); end
end
module Feature
  def self.append_features(base)
    puts "hook #{base}"
    x, *(base = Other).slot = super
  end
  def hi = :hi
end
class A
  include Feature
end
p A.new.hi rescue p $!.class
p Other.new.respond_to?(:hi)
