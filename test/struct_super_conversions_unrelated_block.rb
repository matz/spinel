# A to_h with a block on an Array or a Hash runs the builtin's to_h, so it does
# not stop a Struct's own to_h from reaching Struct#to_h through super.
S = Struct.new(:x) do
  def to_h
    super.merge(y: 2)
  end
end

p S.new(1).to_h
p [1, 2].to_h { |v| [v, v * 10] }
pairs = { a: 1 }
p pairs.to_h { |k, v| [v, k] }
