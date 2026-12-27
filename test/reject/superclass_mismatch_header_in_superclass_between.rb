# `class T` in the superclass's body, between the two `class C < T` headers,
# rebinds T for the second one: Sub's lookup of T reaches Base::T. The two
# references are not one read, so the mismatch is refused.
class S; end
T = S
class Base; end
class Sub < Base
  class C < T; end
end
class Base
  class T; end
end
class Sub
  class C < T; def x = 1; end
end
p Sub::C.superclass
