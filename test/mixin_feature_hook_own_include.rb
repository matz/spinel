# A feature hook in a program that defines an `include` of its own: the
# mixin is Module's, and the hook's super does not reach the program's.
module Over
  def include(*mods) = ($over = mods)
end
module Sup
  def self.append_features(base)
    base.extend Over
    super
  end
  def m = :m
end
class C3
  include Sup
end
p $over, C3.include?(Sup), C3.new.respond_to?(:m)
