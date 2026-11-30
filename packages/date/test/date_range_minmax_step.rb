# minmax, step and % on a Range of Dates: the ends, and the members from the
# begin by its own + n.
require "date"
r = Date.new(2024, 1, 1)..Date.new(2024, 1, 10)
p r.minmax.map(&:day)
p r.step(3).map(&:day)
p (r % 4).map(&:day)
q = Date.new(2024, 1, 1)...Date.new(2024, 1, 10)
p q.step(3).map(&:day)
p q.minmax.map(&:day)
