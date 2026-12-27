# A program that defines is_a? itself can take x.is_a?(Complex)'s branch
# without a Complex: the Complex it makes there still reaches Math.sqrt.
class Anything
  def is_a?(k) = true
end

def maybe(x)
  x.is_a?(Complex) ? Complex.rect(-4, 0) : 4
end

[maybe(Anything.new), maybe(1)].each { |v| p Math.sqrt(v) }
