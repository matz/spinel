# A Range with a true or false end keeps it: the Integer representation
# read the boolean as 0 or 1, so (false..) inspected as 0.. and its begin
# answered 0, and (false..false) raised TypeError. true beside false, or
# beside an Integer, is CRuby's ArgumentError.

x = (1 == 2)
y = (1 == 1)
r = (x..)
p r, r.begin, r.end, r.exclude_end?, r.first
r = (..y)
p r, r.begin, r.end, r.to_s, r.inspect
r = (x..x)
p r, r.begin, r.end, r == (x..x)
r = (y...)
p r, r.end
r = (x..nil)
p r, r.begin
r = (nil..y)
p r, r.end
begin
  p((x..y))
rescue ArgumentError => e
  p e
end
begin
  p((y..1))
rescue ArgumentError => e
  p e
end
a = [x, y]
r = (a[0]..)
p r, r.begin
