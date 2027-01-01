# spinel: int64
# A call behind is_a?(Integer), beside a class with its own method of the name:
# Bignums, and a variable the branch writes before the call.
class Big
  def initialize(v) = @value = v
  def to_i = @value || 0
  def succ = "big"
end
def one(x) = x.is_a?(Integer) ? x.to_i : -1
def two(x)
  if x.is_a?(Integer)
    x.succ
  else
    x.to_s.size
  end
end
def three(x)
  x.is_a?(Integer) ? (x = Big.new(9); x.to_i) : -1
end
def four(x) = x.kind_of?(Integer) ? 0 : x.to_i
vals = [3, 2**70, Big.new(5), Big.new(2**65), nil, 2.5]
vals.each { |v| p one(v); p two(v) unless v.is_a?(Big); p three(v); p four(v) }
