# `m::Type = v` where classes in two scopes are named Type and m is a
# value: which module the write is to is known only at run time, so it is
# refused.
module M
  class A; class Type; end; end
  class B; class Type; end; end
  class None; end
end
m = M::None
m::Type = 5
p M::None::Type
