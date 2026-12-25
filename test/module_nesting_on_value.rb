# Module.nesting called on a value that may hold Module answers the
# lexical nesting of the call, as on the constant.
module Outer
  p [Module, "x"][0].nesting
  class In
    def self.n = [Module, 1][0].nesting
  end
end
p Outer::In.n
p [Module, 1][0].nesting
