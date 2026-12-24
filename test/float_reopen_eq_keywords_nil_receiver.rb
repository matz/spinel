# A receiver that may be nil answers nil's own == and != where a Float
# reopening defines them with another return.
class Float
  def ==(x:, y:)
  end

  def !=(o) = :ne
end

def compare(v, z) = v.==(x: 1 / z, y: 2)
p compare(1.0, 1), compare(nil, 1)

def differ(v) = v != 3
p differ(4.0), differ(nil)

w = [2.5, nil][ARGV.size + 1]
r = w.==(x: 1, y: 2)
p r
