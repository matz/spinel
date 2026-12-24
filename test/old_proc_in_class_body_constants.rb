class B
  proc { P = 5 }.call
  V = 1
end
p B.constants.sort
p B.const_defined?(:P)
