# A mixin hook may be called with any module (`H.included(Module)`), so a
# method it defines on its parameter under a computed name may be the
# `refine` a module's body calls: the refinement is refused.
module H
  def self.included(mod)
    mod.define_method("ref" + "ine") { |*| puts "custom refine" }
  end
end
H.included(Module)
module M
  refine Integer do
  end
end
