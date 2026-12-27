# A class-level is_a? can take x.is_a?(Complex)'s branch without a Complex:
# the Complex made there still reaches Math.sqrt.
class Anything
  def self.is_a?(k) = true
end

def maybe(x)
  x.is_a?(Complex) ? Complex.rect(-4, 0) : 4
end

[maybe(Anything), maybe(1)].each { |v| p Math.sqrt(v) }
