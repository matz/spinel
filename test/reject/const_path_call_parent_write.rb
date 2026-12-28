# `tr()::Type ||= v` where classes in two scopes are named Type: which one
# the write asks for is the one the call's answer holds, at run time, and a
# write's target takes no expression of that kind, so it is refused.
module M
  class A; class Type; end; end
  class B; class Type; end; end
end
def tr = M::A
tr()::Type ||= 5
p M::A::Type
