# A send that reaches a top-level method answers the value its block's
# break hands back, as any call whose block breaks does.

def probe = (yield; 1)
def probe2(a, b = 2) = (yield a + b; a)

class O; end

o = O.new
x = o.send(:probe) { break "stop" }
p x
p x.class
p o.send(:probe) { 2 }
p o.__send__(:probe) { break :sym }
p o.send(:probe) { break }
p 3.send(:probe) { break 2.5 }
p [o.send(:probe) { break 1 }, o.send(:probe) { 5 }]
p o.send(:probe2, 4) { |v| break v * 10 }
p o.send(:probe2, 4, 5) { |v| v }

def tail_send(r) = r.send(:probe) { break [:t] }
p tail_send(o)
p tail_send("s")

boxed = [o, 7, "str"]
boxed.each { |r| p r.send(:probe) { break r.class } }

def flag(r, stop)
  r.send(:probe) { break :early if stop; nil }
end
p flag(o, true)
p flag(o, false)
