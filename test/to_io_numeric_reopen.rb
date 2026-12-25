# IO.select converts through a to_io reopened on Numeric, whose self is boxed
class Numeric
  def to_io(d = 1) = $w
end
class VNumeric < Numeric; end
r, $w = IO.pipe
v = VNumeric.new
p v.to_io.equal?($w)
p IO.select(nil, [v], nil, 0)[1].size
