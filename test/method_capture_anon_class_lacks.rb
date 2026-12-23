# `o.method(:foo)` on an instance of an anonymous class held in a local
# answered a Method of a foo nothing defines, where CRuby raises NameError:
# the capture's wrapper took the receiver boxed, as a class value's
# instance is typed when the wrapper is made, and the test of the name was
# emitted for a receiver that stays boxed alone, which this one, narrowed
# to its class later, did not. And the NameError a typed instance of an
# anonymous class raised named the class by the compiler's own name.
def t; yield; rescue Exception => e; "#{e.class}: #{e.message.sub(/0x\h+/, '0x..')}"; end
klass = Class.new { def bar; end }
o = klass.new
p t { o.method(:foo) }
p t { klass.new.method(:foo) }
p t { o.method(:bar).name }
p t { o.public_method(:foo) }
k3 = Class.new(Object) { def bar; end }
p t { k3.new.method(:foo).call }
K2 = Class.new { def bar; end }
p t { K2.new.method(:foo) }
p t { o.respond_to?(:foo) }
