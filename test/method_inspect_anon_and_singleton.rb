# spinel: gc-stress
# Method#inspect names a Class.new class and the receiver of an object's
# singleton method by the text Class#inspect and Object#inspect write.
def clean(s) = s.sub(/ \S+:\d+>/, ">")
k = Class.new { def am(a) = a; def self.cm(b) = b }
o = Object.new
def o.sg(a) = a
# a bound Method inspected straight away is held by nothing else
um = k.instance_method(:am)
s = um.bind(k.new).inspect
puts clean(s).gsub(/0x\h+/, "0xX")
m = k.new.method(:am)
puts clean(m.inspect).gsub(/0x\h+/, "0xX")
puts clean(m.unbind.inspect).gsub(/0x\h+/, "0xX")
puts clean(k.instance_method(:am).inspect).gsub(/0x\h+/, "0xX")
puts clean(k.method(:cm).inspect).gsub(/0x\h+/, "0xX")
puts clean(o.method(:sg).inspect).gsub(/0x\h+/, "0xX")
p m.inspect.include?(k.inspect), k.method(:cm).inspect.include?(k.inspect)
p o.method(:sg).inspect.include?(o.inspect)
p m.inspect == m.to_s
u = k.new.method(:am).unbind
puts clean(u.inspect).gsub(/0x\h+/, "0xX")
p u.inspect.include?(k.inspect), u.class
Later = k
puts clean(m.inspect), clean(u.inspect), clean(k.method(:cm).inspect)
