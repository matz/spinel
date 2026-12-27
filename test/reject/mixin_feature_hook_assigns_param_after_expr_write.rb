# spinel: reject-unsupported: a mixin hook that assigns to its parameter ahead of its super
# An expression write, then a write in a begin block, then the super: the
# begin block's write is seen even after the expression write.
class Other; end
module Feature
  def self.append_features(base)
    puts "hook #{base}"
    ARGV.size > 99 && (base = nil)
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
