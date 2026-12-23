# A refine whose value the program reads (the module body's value, the
# Refinement): the refinement is refused.
R = module Ext
  refine Integer do
    def double = self * 2
  end
end
p R.class
