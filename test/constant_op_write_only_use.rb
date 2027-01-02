# A `&&=` or `||=` read as a value that is the only use of a constant other modules and the top level have too.
ONLY = 9
module Left; ONLY = 1; end
module Right
  ONLY = 2
  p((ONLY &&= 3))
end
module Third
  ONLY = 4
  p((ONLY ||= 5))
end
