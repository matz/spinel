# append_features and prepend_features called directly on a module: a frozen
# target is refused before the module is inserted, and an undef of the method
# on the module is honored before the builtin one.
module M; def marker = :present; end
class Frozen; end
Frozen.freeze
begin; M.send(:append_features, Frozen); rescue => e; puts e.class; end
begin; M.send(:prepend_features, Frozen); rescue => e; puts e.class; end
p Frozen.ancestors.include?(M)
class Frozen2; end
Frozen2.freeze
begin; Frozen2.include(M); rescue => e; puts e.class; end
p Frozen2.ancestors.include?(M)

module Undef
  def self.append_features(b) = super
  def self.prepend_features(b) = super
  class << self
    undef_method :append_features
    undef_method :prepend_features
  end
end
class Target; end
begin; Undef.send(:append_features, Target); rescue NoMethodError; puts "NoMethodError"; end
begin; Undef.send(:prepend_features, Target); rescue NoMethodError; puts "NoMethodError"; end
begin; Target.include(Undef); rescue NoMethodError; puts "NoMethodError"; end
p Target.ancestors.include?(Undef)
