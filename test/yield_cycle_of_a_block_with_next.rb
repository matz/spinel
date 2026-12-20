# A countless cycle on a yield whose block answers more than one kind of
# value (by next on one branch, its tail on the other) cycles the value
# the block answered.

def w = p(yield.cycle.first(3))
w { next 1..2 if ARGV.size == 99; ["x", "y"] }
w { next ["a"] if ARGV.empty?; 3..4 }

def t = yield.cycle.take(5)
p t { next [1, 2] if ARGV.empty?; "no".."np" }

def c = yield.cycle.class
p c { next 1..2 if ARGV.size == 99; [1] }

def f = yield.to_a.cycle.first(4)
p f { next 1..2 if ARGV.empty?; [:a] }
