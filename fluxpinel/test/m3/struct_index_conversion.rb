pair = Struct.new(:left, :right).new(1, 2)
index = Object.new
def index.to_int = -1
p pair[1.9], pair[index], pair.dig(0.5), pair.dig(-3.5)
p pair.values_at(1.0, index, 0, 0..1)
pair[index] = {n: 3}
pair[-0.9] = 4
p pair[:left], pair["right"], pair.dig(index, :n)

bad = Object.new
def bad.to_int = "x"
[true, nil, bad, 2.1, -3.2, Float::NAN, Float::INFINITY, 2**35, 2**70].each do |key|
  begin
    p pair[key]
  rescue TypeError, IndexError, RangeError => e
    p [e.class, e.message]
  end
end
begin
  pair.values_at(:left)
rescue TypeError => e
  p e.message
end

keyword_pair = Struct.new(:left, :right, keyword_init: true)
p keyword_pair.new(**{0.5 => 5, index => 6}).to_a
