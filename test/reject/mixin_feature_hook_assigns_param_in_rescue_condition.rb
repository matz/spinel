# spinel: reject-unsupported: a mixin hook that assigns to its parameter ahead of its super
# The write of the parameter stands in a rescue's exception list, which runs ahead
# of the rescue body's super: the super mixes the module into Other.
class Other; end
module Feature
  def self.append_features(base)
    puts "hook #{base}"
    begin; raise "x"; rescue (base = Other; StandardError); super; end
  end
  def hi = :hi
end
class A; include Feature; end
p((A.new.hi rescue $!.class)); p Other.new.respond_to?(:hi)
