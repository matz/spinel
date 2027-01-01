# A top-level def's Method that a parameter holds, unbound and bound to another object.
def who = self
def detach(m) = m.unbind
held = [detach(method(:who))]
p held[0].bind(7).call, held[0].bind("s").call
$u = detach(method(:who))
p $u.bind_call(7)
