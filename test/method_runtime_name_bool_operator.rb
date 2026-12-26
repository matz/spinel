# false.method(name) and true.method(name) with a name the run gives find
# FalseClass's and TrueClass's own operators, & | ^ and ===, as a literal
# name does.
def id(v) = v
h = { t: true.method(:nil?), f: false.method(id(:&)) }
p h[:t].receiver, h[:f].receiver
m = false.method(id(:&))
p m.call(true), m.arity, m.name, m.owner
p true.method(id(:^)).call(true), false.method(id(:|)).call(1), true.method(id(:===)).call(true)
