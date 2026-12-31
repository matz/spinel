# A to_h with a block on a value of unknown type may reach a Data's or a
# Struct's own to_h. Its bare super answers the member Hash without a block and
# runs the block it is given, whichever call it is.
Match = Data.define(:field, :sense) do
  def to_h = super.compact
end

Point = Struct.new(:x, :y) do
  def to_h
    h = super()
    h.merge(z: 0)
  end
end

def pick(n) = [Match.new(field: "gloss", sense: nil), Point.new(1, 2), { a: 1 }, [[:b, 2]]][n]

4.times { |n| p pick(n).to_h }
p pick(0).to_h { |k, v| [k.to_s, v] }
p pick(1).to_h { |k, v| [k, v * 10] }
p pick(2).to_h { |k, v| [v, k] }
p [Match.new(field: "a", sense: 1), Point.new(3, 4)].map(&:to_h)
