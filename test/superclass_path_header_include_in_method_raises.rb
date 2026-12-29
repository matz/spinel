# A path header whose superclass constant may name another class once a
# method mixes a module into the body: the mismatch still raises.
class S; end
T = S
module Mx; class T; end; end
class Foo; end
class Foo::C < S; end
def mix = Foo.include(Mx)
mix
class Foo
  begin
    class Foo::C < T; def x = 1; end
  rescue TypeError => e
    puts e.message
  end
  p C.new.respond_to?(:x)
end
