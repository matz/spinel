# map!, collect! and the block form of fill store what their block answers,
# a value whose kind the run time decides on a boxed receiver (an operator on
# a boxed element), into an Array of Integers the receiver may be: on a boxed
# local, through a parameter and through a send by a run-time name
def f(o) = o.collect! { |v| v * 2.5 }
def g(o) = o.fill { |i| i * 1.5 }
def h(o) = o.map! { |v| v + 1 }
def s(o, m, *a, &b) = o.__send__(m, *a, &b)

k = ARGV.size
x = [[1, 2, 3], +"abc"][k]
p x.collect! { |v| v * 2.5 }
p f([[1, 2, 3], +"abc"][k])
p g([[1, 2, 3], +"abc"][k])
p h([[1, 2, 3], +"abc"][k])
p h([4, 5])
p s([[1, 2, 3], +"abc"][k], :map!) { |v| v * 2.5 }
p s([[1, 2, 3], +"abc"][k], :collect!) { |v| v.to_s }
y = [[1, 2], {a: 1}][k]
p y.map! { |v| [v] }
