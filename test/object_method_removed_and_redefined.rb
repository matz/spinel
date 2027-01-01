# A method of Object that is removed and defined again: a call on a class that
# had its own meets the version live at each point, whatever superclass it has.
def attempt
  yield
rescue NoMethodError => e
  e.message
end

class Plain; end
class Explicit < Object; end
class Base; end
class Derived < Base; end
Record = Struct.new(:a)

def show
  p [attempt { Plain.new.foo }, attempt { Explicit.new.foo }, attempt { Derived.new.foo }, attempt { Record.new(1).foo }]
end

class Object; def foo = 4; end
class Plain; def foo = 7; end
class Explicit; def foo = 8; end
class Derived; def foo = 9; end
class Record; def foo = 10; end
p attempt { Plain.new.foo }
show
class Plain; remove_method :foo; end
class Explicit; remove_method :foo; end
class Derived; remove_method :foo; end
class Record; remove_method :foo; end
p attempt { Plain.new.foo }
p attempt { Plain.new.send(:foo) }
p attempt { [Plain.new, 1][0].foo }
show
class Object; def foo = 40; end
p attempt { Plain.new.foo }
p attempt { Plain.new.send(:foo) }
p attempt { [Plain.new, 1][0].foo }
show
class Object; remove_method :foo; end
p attempt { Plain.new.foo }
p Plain.new.respond_to?(:foo), Plain.method_defined?(:foo)
show
class Object; def foo = 5; end
p Plain.new.foo
p Plain.new.respond_to?(:foo), Plain.method_defined?(:foo)
show

# ...called on self from a method, and by super
class Caller
  def call_bar = bar()
  def bar = :own
end
class Above < Caller
  def bar = [:above, super]
end
class Object; def bar = :first; end
p Caller.new.call_bar, Above.new.bar
class Caller; remove_method :bar; end
p Caller.new.call_bar, Above.new.bar
class Object; def bar = :second; end
p Caller.new.call_bar, Above.new.bar
class Object; undef_method :bar; end
p attempt { Caller.new.call_bar }, attempt { Above.new.bar }

# ...taking arguments, and answering another type each time
class Taker; def baz(a) = [:own, a]; end
class Object; def baz(a) = a; end
p Taker.new.baz(1)
class Taker; remove_method :baz; end
p Taker.new.baz(2)
class Object; def baz(a, b = "b") = "#{a}#{b}"; end
p Taker.new.baz(3)
class Object; define_method(:baz) { |a| a.to_s.to_sym }; end
p Taker.new.baz(4)

# ...and a respond_to? alone
class Asked; end
class Object; def qux = 1; end
class Asked; def qux = 2; end
p Asked.new.qux, Asked.new.respond_to?(:qux)
class Asked; remove_method :qux; end
p Asked.new.respond_to?(:qux)
class Object; remove_method :qux; end
p Asked.new.respond_to?(:qux)
class Object; def qux = 3; end
p Asked.new.respond_to?(:qux)
