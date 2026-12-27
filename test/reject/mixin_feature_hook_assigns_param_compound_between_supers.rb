# spinel: reject-unsupported: a mixin hook that assigns to its parameter ahead of its super
# A compound write between two supers runs ahead of the second super.
class Other; end
module Feature
  def self.append_features(base)
    puts "hook #{base}"
    super
    base &&= Other
    super
  end
  def hi = :hi
end
class A
  include Feature
end
p A.new.hi rescue p $!.class
p Other.new.respond_to?(:hi)
