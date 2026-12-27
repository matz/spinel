# spinel: reject-unsupported: a mixin hook that assigns to its parameter ahead of its super
# The write of the parameter stands in a when condition, and the super in the case's
# else: the when runs first, so the super mixes the module into Other.
class Other; end
module Feature
  def self.append_features(base)
    puts "hook #{base}"
    case 5
    when (base = Other) then 1
    else super
    end
  end
  def hi = :hi
end
class A; include Feature; end
p((A.new.hi rescue $!.class)); p Other.new.respond_to?(:hi)
