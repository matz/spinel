# An ivar --rbs declares Array[untyped] (as --emit-rbs writes it) takes a
# typed Array nothing else holds (`Array.new(2, 0.0)`, a builtin's new
# Array) converted into the general one, as it does with no signature.
# Read back, the store was refused as a contradicted seed.
class Forest
  def initialize
    @buf = Array.new(2, 0.0)
    @n = (1..3).to_a
    @m = "a b".split
  end
  def foreign
    @other = @buf
    @other << "str"
    @n << :x
    @m << 1
  end
  def all = [@buf, @n, @m]
end
f = Forest.new
f.foreign
p f.all
