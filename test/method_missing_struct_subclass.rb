class St < Struct.new(:x, :y)
  def method_missing(n, *a) = "MM:#{n}"
end
s = St.new(1, 2)
p s.x
p s.to_a
p s.members
s.x = 5
p s.x
