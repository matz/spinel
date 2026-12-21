# A refinement no `using` activates, in a program that asks a module for its
# refinements: the refinement is refused.
module Ext
  refine Integer do
    def double = self * 2
  end
end
p Ext.refinements.size
