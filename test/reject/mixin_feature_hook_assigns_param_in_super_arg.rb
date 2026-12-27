# spinel: reject-unsupported: a mixin hook that assigns to its parameter ahead of its super
# A write inside the super's own arguments runs before the super.
class Other; end
module Feature
  def self.append_features(base)
    puts "hook #{base}"
    super(base = Other)
  end
  def hi = :hi
end
class A
  include Feature
end
p A.new.hi rescue p $!.class
