# A refinement a `send(:using, ..)` may activate: the refinement is refused.
module Ext
  refine Integer do
    def double = self * 2
  end
end
send(:using, Ext)
p 3.double
