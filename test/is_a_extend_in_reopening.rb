# is_a?, === and the like on a class, for a module it extends in a reopening:
# false until that statement has run, and for good where it never does.
module Late
  def late = :late
end
module Never; end
module Both; end
class C; end
p C.is_a?(Late), Late === C, C.kind_of?(Never)
class C; extend Late; end
p C.is_a?(Late), Late === C, C.late

class C
  extend Never
end if ARGV.size > 3
p C.is_a?(Never), C.respond_to?(:late)

# a subclass asks its parent's
class Child < C; end
p Child.is_a?(Late), Child.is_a?(Never), Child.is_a?(Both)
class C; extend Both; end
p Child.is_a?(Both), C.is_a?(Both)

# a reopening in a rescued begin
class D; end
begin
  class D
    raise "x" if ARGV.empty?
    extend Late
  end
rescue => e
  p e.message
end
p D.is_a?(Late), [C, D].grep(Late), [C, D].any?(Both)

def kind(x)
  case x
  when Never then :never
  when Late then :late
  else :none
  end
end
p kind(C), kind(D), kind(1)

# a module extended again, and a module that brings another
module Outer
  include Late
end
class E; end
x = E
p x.is_a?(Outer), x.is_a?(Late)
class E; extend Outer; end
p x.is_a?(Outer), x.is_a?(Late), x.late
class E; extend Late; end
p E.is_a?(Late)

# a module as the receiver
module M; end
p M.is_a?(Late), M.is_a?(Module)
module M; extend Late; end
p M.is_a?(Late), M.late

# one in the first body holds from there on, and so does its repeat
class F
  p is_a?(Both)
  extend Both
  p is_a?(Both)
end
class F; extend Both; end
p F.is_a?(Both)
