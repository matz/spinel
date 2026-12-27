# spinel: reject-unsupported: a mixin hook that assigns to its parameter ahead of its super
# The write of the parameter ahead of the super stands in a begin block; the super
# then mixes the module into Other, and the hook left as it is would not run.
class Other; end
module Feature
  def self.append_features(base)
    puts "hook #{base}"
    begin; base = Other; end
    super
  end
  def hi = :hi
end
class A
  include Feature
end
p A.new.hi rescue p $!.class
p Other.new.respond_to?(:hi)
p A.ancestors.take(2)
