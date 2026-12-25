# Time.at(sec, n, unit, in: zone) of objects that convert to numbers
class Num
  def initialize(r) = @r = r
  def to_r = @r
  def to_int = @r.to_i
end
t = Time.at(Num.new(3/2r), Num.new(5r), :nsec, in: "UTC")
p t, t.nsec
t = Time.at(0, Num.new(5r), :millisecond, in: "+09:00")
p t, t.nsec
t = Time.at([Num.new(2r), 1][0], 5, :nsec, in: "UTC")
p t, t.nsec
begin
  Time.at(Object.new, 5, :nsec, in: "UTC")
rescue TypeError => e
  puts e.message
end
