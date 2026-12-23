class Foo; end
class Base; class Foo; def who = "base"; end; end
module Inc; class Foo; def who = "inc"; end; end
class Kid3 < Base; include Inc; end
def f(v) = v::Foo.new.who
puts f(Kid3)
