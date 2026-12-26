# spinel: reject-unsupported: a mixin hook that assigns to its parameter ahead of its super
# The write of the parameter and the super stand in one begin block, so the
# super mixes the module into Other; the hook left as it is would not run.
class Other; end
module Feature
  def self.append_features(base)
    puts "hook #{base}"
    begin; base = Other; super; end
  end
  def hi = :hi
end
class A
  include Feature
end
p A.new.hi rescue p $!.class
p Other.new.respond_to?(:hi)
