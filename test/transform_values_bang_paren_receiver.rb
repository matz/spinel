# transform_values! / transform_keys! with a block argument on a
# parenthesized receiver: the leading statements run once.
class H < Hash
  def dup = nil
  def tv(&block) = dup.tap { |h| (1; h).transform_values!(&block) }
end
p H.new.tv { |v| v } if ARGV.size > 99

class G < Hash
  def tv(&block) = dup.tap { |h| (1; h).transform_values!(&block) }
end
g = G.new
g[:a] = 1
p g.tv { |v| v + 1 }

$n = 0
h = { a: 1, b: 2 }
dbl = proc { |v| v * 2 }
p(($n += 1; h).transform_values!(&dbl))
p h
p $n
up = proc { |k| k.to_s.upcase }
p(($n += 1; (h)).transform_keys!(&up))
p h
p $n
