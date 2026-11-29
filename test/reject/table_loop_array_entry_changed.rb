# A class body's loop over an Array literal that sets constants unrolls only
# where the variable naming a constant is read and never called on: here
# `n << "x"` changes the entry, and the name with it (CRuby defines Ax),
# where a copy would change a literal of its own. The loop stays as
# written, which Spinel refuses.
module M
  %w[A].each { |n| n << "x"; const_set(n, 1) }
end
p M.constants
