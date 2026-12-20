# A method of a computed name defined in Module's body may be the `refine` a
# module's body calls: the refinement is refused.
class Module
  name = "ref" + "ine"
  define_method(name) { |*| puts "custom refine" }
end
module M
  refine Integer do
  end
end
