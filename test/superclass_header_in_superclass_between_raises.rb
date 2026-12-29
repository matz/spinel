# `class T` in the superclass's body, between the two `class C < T` headers,
# rebinds T for the second one: Sub's lookup of T reaches Base::T, so the
# second header raises the superclass mismatch and its body does not run.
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
  begin
    class C < T; def x = 1; end
  rescue TypeError => e
    puts e.message
  end
end
p Sub::C.superclass, Sub::C.new.respond_to?(:x)
