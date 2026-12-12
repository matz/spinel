# A method whose signature returns self and whose blockless call returns
# to_enum(:m): the `__to_enum_m` generator made from its def answers an
# Enumerator, not the signature's self
class Params
  def initialize(h) = (@h = h)

  #: () ?{ (untyped, untyped) -> untyped } -> self
  def select!(&block)
    return to_enum(:select!) unless block
    @h = @h.select(&block)
    self
  end

  #: () ?{ (untyped, untyped) -> untyped } -> self
  def reject!(&block)
    return enum_for(:reject!) unless block
    @h = @h.reject(&block)
    self
  end

  def to_h = @h
end

pr = Params.new({ a: 1, b: 2, c: 3 })
p pr.select! { |k, v| v > 1 }.to_h
p pr.reject! { |k, v| k == :c }.to_h
p pr.to_h.size
