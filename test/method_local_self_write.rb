# A local holding a Method that is written from itself (`m = m`, or
# through another local) compiles: the scan of its writes stops.
def twice = yield
m = method(:twice)
m.call { m = m }
p 1
a = method(:twice)
b = a
a = b
p a.call { 2 }
