# A store into the Array a yield answers puts the value into the Arrays the
# callers' blocks build, whatever element kind each holds.
def add
  v = yield
  v << 0
  v
end
p add { [1.5] }
p add { ["a"] }

def direct = (yield << 7)
p direct { [2.5] }
p direct { [:s] }

def store
  v = yield(3)
  v[1] = 9
  v.push(10)
  v
end
p store { |n| [n * 0.5] }
p store { |n| next ["n"] if n > 1; ["m"] }
p store { |n| a = ["x"] * n; a }

def fwd(&b) = add(&b)
p fwd { [4.5] }
p fwd { ["f"] }

def twice
  v = yield
  w = yield
  v << 1
  w << 2.5
  [v, w]
end
p twice { [1] }
p twice { ["t"] }

def inner
  out = nil
  [1].each { out = yield; out << :k }
  out
end
p inner { [0.5] }
p inner { [3] }
