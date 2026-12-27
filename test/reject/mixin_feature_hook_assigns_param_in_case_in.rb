# spinel: reject-unsupported: a mixin hook that assigns to its parameter ahead of its super
# A case/in pattern binds the parameter ahead of the super.
class Other; end
module Feature
  def self.append_features(base)
    puts "hook #{base}"
    case Other
    in base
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
