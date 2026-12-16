class Tuple
  def to_h
    yield :test, 1
  end
  alias to_hash to_h

  def method = :get
end

Piece = Data.define(:word, :reading) do
  def to_h = super.compact
end

p Piece.new("word", nil).to_h
tuple = Tuple.new
p tuple.to_h { |key, value| { key => value } }
p tuple.to_hash { |key, value| [key, value] }
p tuple.method
p tuple.send(:to_h) { |key, value| [value, key] }
