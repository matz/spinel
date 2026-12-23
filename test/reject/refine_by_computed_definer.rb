# A `refine` the program may define itself under a computed name
# (`define_singleton_method("ref#{'ine'}")`): the module's own method runs,
# not Module#refine, so the call stays and the refinement is refused.
module M
  define_singleton_method("ref#{'ine'}") { |*| puts "custom call" }
  refine Integer do
  end
end
