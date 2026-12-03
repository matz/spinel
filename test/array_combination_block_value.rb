# combination, permutation, their repeated forms, each_slice and each_cons
# with a block answer the receiver Array, also as the value of a method, a
# proc or a block handed to a yielding method.
def g = [1, 2].combination(1) { }
p g
pr = proc { [1, 2].permutation(1) { } }
p pr.call

def f = yield
p f { [1, 2].combination(1) { } }
p f { [1, 2].permutation(1) { } }
p f { [1, 2].repeated_permutation(1) { } }
p f { [1, 2].repeated_combination(1) { } }
p f { [1, 2].each_slice(1) { } }
p f { [1, 2, 3].each_cons(2) { } }

$calls = 0
def src
  $calls += 1
  [1, 2, 3]
end
def pairs
  out = []
  src.combination(2) { |c| out << c.sum }
end
p pairs
p $calls

def floats = [1.5, 2.5].permutation { |x| x }
p floats
def mixed = [1, "x", :y].each_slice(2) { |s| s }
p mixed
q = lambda { [[1, 2], [3]].repeated_combination(2) { } }
p q.call
seen = []
r = f { [3, 4, 5].each_cons(2) { |w| seen << w.sum } }
p r
p seen
