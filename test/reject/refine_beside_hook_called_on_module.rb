# A mixin hook the program calls itself with a core module (`H.included(Module)`)
# extends Module, whose new method then defines a `refine` of its own on it:
# the refinement is refused.
module X
  def mk(n) = define_method(n) { |*| puts "custom refine" }
end
module H
  def self.included(mod) = mod.extend(X)
end
H.included(Module)
Module.mk(("ref" + "ine").to_sym)
module M
  refine Integer do
  end
end
