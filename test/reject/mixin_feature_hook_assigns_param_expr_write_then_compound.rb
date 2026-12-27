# spinel: reject-unsupported: a mixin hook that assigns to its parameter ahead of its super
# An expression write, a super, then a compound write ahead of a second super.
class Other; end
module Feature
  def self.append_features(base)
    ARGV.size > 99 && (base = nil)
    super
    base += 0 if base.is_a?(Integer)
    super
    puts "hook #{base}"
  end
  def hi = :hi
end
class A
  include Feature
end
p A.new.hi rescue p $!.class
