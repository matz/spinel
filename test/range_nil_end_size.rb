# An endless Range written with an explicit nil end counts forever, as one
# with the end left out does: #size and #count are the Float Infinity.
p (1..nil).size
p [(1..nil).size]
p (1...nil).count
r = (1..nil)
p r.size
p r.count
p (1..nil).first(3)
