# A yielding method that creates a proc which `return`s is emitted as one
# function. Its return, an empty Array typed only after that, is the
# Array, not the Integer slot declared for a return not typed yet.
def run(m)
  pr = proc { return m }
  yield m
  m
end

m = []
p run(m) { |a| a << 1 }
