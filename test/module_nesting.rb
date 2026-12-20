p Module.nesting
module Outer
  class Inner
    def nest = Module.nesting
    module Deep
      X = [1].map { Module.nesting }
    end
  end
  p Module.nesting
  class Outer
    p Module.nesting
  end
end
class Outer::Inner::Deep::Leaf
  p Module.nesting
end
p Outer::Inner.new.nest
p Outer::Inner::Deep::X
def top = Module.nesting
p top
