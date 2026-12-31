# spinel: int64
# A program's own is_a? may say Integer for its class, whose to_i then answers.
class Fake
  def is_a?(k) = k == Integer || super
  def to_i = "fake"
end
def t(x) = x.is_a?(Integer) ? x.to_i : "no"
[1, Fake.new, 2**66, "s"].each { |v| p t(v) }
