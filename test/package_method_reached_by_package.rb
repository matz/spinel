# Methods of a package that only the package itself reaches, once one of its
# methods is reached late (here Set's, by a to_set of a boxed receiver): by an
# alias it makes of an operator, and by an operator assignment (Set#hash).
# The program names none of them, so do not add a use of one here.
require "date"

r = Date.new(2026, 1, 1)..Date.new(2026, 1, 3)
xs = [r, [1, 2, 2]]
p xs[0].to_set.size
p xs[1].to_set.size
p xs[1].to_set.include?(2)
