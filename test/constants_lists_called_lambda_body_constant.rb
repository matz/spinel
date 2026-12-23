# Module#constants lists a constant a literal lambda or proc called in the
# class body sets, as a statement of the body is listed.
class B
  -> { Y = 2 }.call
end
p B::Y
p B.constants
p B.const_defined?(:Y)
module Mod
  Z = 3
end
class A
  W = 1
end
class C < A
  proc { V = 4 }.call
  include Mod
end
p C.constants.sort
class D
  -> { U = 5 }
end
p D.constants

# A block given to the call does not stop the body from running.
class WithBlock
  -> { Y = 2 }.call { }
  p constants.sort
end
