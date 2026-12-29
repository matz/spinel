# An object BasicObject.new makes that has methods of its own is still a BasicObject: its class and the text of its
# NoMethodError name no class of the compiler's.
def try
  yield
rescue NoMethodError => e
  puts e.message.sub(/0x\h+/, "XX")
end
NONE = BasicObject.new
def NONE.inspect = "none"
def NONE.nil? = true
puts NONE.inspect
try { NONE.foo }
p Kernel.instance_method(:class).bind_call(NONE)
b = BasicObject.new
try { b.foo }
def b.hi = 1
try { b.foo(1) }
try { b % 1 }
try { b.__send__(:"%s") }
class Blank < BasicObject; end
z = Blank.new
try { z.foo }
def z.hi = 1
try { z.foo }
try { z % 1 }
o = Object.new
def o.hi = 1
try { o.foo }
try { Blank.new.foo }
[b, z, o, NONE].each { |x| p Kernel.instance_method(:class).bind_call(x) }
k = Kernel.instance_method(:class).bind_call(b)
p k == BasicObject, k.name, k.superclass, Kernel.instance_method(:is_a?).bind_call(b, BasicObject)
p Kernel.instance_method(:instance_of?).bind_call(b, BasicObject),
  Kernel.instance_method(:instance_of?).bind_call(z, Blank),
  Kernel.instance_method(:instance_of?).bind_call(o, Object)
puts Kernel.instance_method(:inspect).bind_call(b).sub(/0x\h+/, "XX")
p BasicObject === b, Object === b, b == b, b.equal?(NONE)
class BasicObject__blank; end
p BasicObject__blank.name, BasicObject__blank.superclass
