# spinel: reject-unsupported: a mixin hook that assigns to its parameter ahead of its super
# The write of the parameter stands in a when condition, which runs ahead of the
# when's super: the super then mixes the module into Other.
class Other; end
module Feature
  def self.append_features(base)
    puts "hook #{base}"
    case Other.new
    when (base = Other)
      super
    end
  end
  def hi = :hi
end
class A
  include Feature
end
p((A.new.hi rescue $!.class))
p Other.new.respond_to?(:hi)
