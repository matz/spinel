# spinel: reject-unsupported: a mixin hook that assigns to its parameter ahead of its super
# An expression write, then a begin whose write follows its super, then a
# second super: the trailing write runs ahead of the second super.
class Other; end
module Feature
  def self.append_features(base)
    puts "hook #{base}"
    ARGV.size > 99 && (base = nil)
    begin
      super
      base = Other
    end
    super
  end
  def hi = :hi
end
class A
  include Feature
end
p A.new.hi rescue p $!.class
p Other.new.respond_to?(:hi)
