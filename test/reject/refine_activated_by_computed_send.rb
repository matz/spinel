# A refinement a `send` of a computed name at the top level may activate
# (`using`, outside any method): the refinement is refused.
module Ext
  refine Integer do
    def double = self * 2
  end
end
send(("us" + "ing").to_sym, Ext)
p 3.double
