# spinel: reject-unsupported: a mixin hook that assigns to its parameter ahead of its super
# The write of the parameter follows the first super inside a begin block, and a
# second super comes after it: that super mixes the module into Other.
class Other; end
module Feature
  def self.append_features(base)
    puts "hook #{base}"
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
p A.new.hi
p Other.new.respond_to?(:hi)
