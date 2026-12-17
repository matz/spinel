def first(x) = x
def second(x) = x
fn = method(:first).to_proc
p fn.call("one")
fn = method(:second).to_proc
p fn.call("two")

def number(x) = x
def flag(x) = x
m = method(:number)
g = m.to_proc
p g[2.5]
m = method(:flag)
g = m.to_proc
p g[false]

def third(x) = x
def factory = method(:third).to_proc
p third(2)
fn = factory
p fn["three"]
