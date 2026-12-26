# spinel: reject-unsupported: a mixin hook that assigns to its parameter ahead of its super
# The write of the parameter stands in an expression and the hook reads the
# parameter outside its super; the hook left as it is would not run.
class Other; end
module Feature
  def self.append_features(base)
    puts "hook #{base}"
    ARGV.empty? && (base = Other)
    super
  end
  def hi = :hi
end
class A
  include Feature
end
p A.new.hi rescue p $!.class
p Other.new.respond_to?(:hi)
