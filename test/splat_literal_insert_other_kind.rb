# unshift, prepend, insert and concat onto an Array literal that holds a splat
x = [1, 2]
p [*x].unshift("a"), [*x].unshift(:s), [*x].unshift(2.5)
p [*x, 3].unshift("a"), [0, *x].prepend(2.5)
p [*x].unshift(nil), [*x, 3].unshift(nil), [0, *x].unshift(nil, :s)
p [*x].insert(0, "a"), [*x].insert(1, :s), [*x].insert(-1, 2.5)
p [*x].concat(["a"]), [*x].concat([2.5], [:s])
p [*1..2].unshift("a"), [*["a"]].unshift(1)
p [*x].unshift(nil, 1), x

def args = (puts "args"; nil)
def elems = (puts "elems"; [1])
p [*elems].unshift(args)

[*x].unshift("a")
[*x].insert(1, "a")
p x

f = [*x]
p f.unshift("b"), f
