# A lambda run in a class body before the body assigns its own V reads
# the top level's V; run after, the class's.
V = 1
class D
  l = -> { V }
  p l.call
  -> { p V }.call
  -> { W = V }.call
  V = 2
  p l.call
end
p D::W
p V
