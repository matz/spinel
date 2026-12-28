# `&.` on a curried Proc: #arity and the other questions it answers itself
# run behind the nil guard, so a nil receiver answers nil.
f = proc { |x, y| x }.curry
p f&.arity
p f&.lambda?
p f&.parameters
p f&.call(1)&.arity

l = lambda { |x, y| x }.curry
p l&.arity

def pick(x) = x ? proc { |a, b| a }.curry : nil
p pick(true)&.arity
p pick(false)&.arity
p pick(false)&.lambda?
p pick(false)&.parameters

def pr(x) = x ? proc { |a| a } : nil
p pr(true)&.arity
p pr(false)&.arity
p pr(false)&.curry
p pr(true)&.curry&.arity
