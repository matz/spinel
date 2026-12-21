# A constant a lambda or a block in a class body writes is the class's,
# and Module#constants lists it once the write has run.
class B
  -> { Y = 2 }.call
  1.times { Z = 3 }
  [].each { W = 4 }
  V = 1
end
p B::Y
p B.constants.sort
p B.const_defined?(:Y)
class C
  l = -> { Q = 1 }
  p constants
  l.call
  p constants
end
