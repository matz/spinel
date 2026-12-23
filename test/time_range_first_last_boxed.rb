# Range#first and #last of a boxed Range of Times (its end's local
# rewritten to a value read out of an Array): its begin and end, and an
# open end's RangeError
a = Time.utc(2026, 1, 1); b = Time.utc(2026, 2, 1)
r = a...b
b = [1, b].last
p r.first.day
p r.last.day
p r.begin.day
p r.min.day
p r.end.month
q = nil..a
q = [1, q].last
begin; q.first; rescue RangeError => e; p e.message; end
p q.last.day
w = a..
w = [1, w].last
begin; w.last; rescue RangeError => e; p e.message; end
p w.first.year
