class C
  $u = (proc { V = 4 }.call)
end
p C.constants

module M
  local = -> { W = 5 }.call
  @result = 1.times { X = 6 }
  @empty = 0.times { Y = 7 }
end
p M.constants.sort
