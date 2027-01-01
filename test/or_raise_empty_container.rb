# An empty Array or Hash ahead of `|| raise(...)` is the container itself.
a = [] || raise("no array")
a << "q"
p a
h = {} || raise("no hash")
h[:a] = 1
p h
def list = Array.new || raise("no list")
b = list
b << 1.5
p b
puts(([] || raise("x")) ? "true" : "false")
