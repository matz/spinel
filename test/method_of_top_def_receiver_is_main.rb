# A Method of a top level def, taken where self is main, answers main as
# its receiver, held in a variable or a container too, and still calls
def d(n) = n * 2
def take = method(:d)
r = method(:d).receiver
p r, r.equal?(self), [method(:d).receiver]
p(("e".dup; method(:d).receiver).equal?(self))
m = method(:d)
p m.call(3), m.to_proc.(4), [1, 2].map(&m)
p m == method(:d), m.receiver.to_s
p take.receiver.equal?(self), take.call(5)
p m.unbind.bind(self).call(6)
