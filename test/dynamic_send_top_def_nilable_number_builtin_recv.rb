# send by a computed name of a top-level def whose answer may be nil, on
# builtin receivers: the Integer or Float it answers, or its nil.
def helper(x = 1) = (y = x * 2; y = nil if x == 0; y)
def fhelper(x = 1.5) = (x > 9 ? nil : x * 2)
h = "hel" + "per"
p 5.send(h), "s".send(h, 3), [1].send(h), 2.5.send(h, 4), :a.send(h, 0)
f = "f" + h
p 5.send(f), "s".send(f, 10.0), [1].send(f, 2.0)
