# An alias under a run-time condition is made as a copy of the def above it,
# but a copy answers __method__ with its own name where CRuby's alias answers
# the original's (this prints :a). Refused, not left undefined.
def a = __method__
c = [1].first == 1
if c
  alias b a
end
p b
