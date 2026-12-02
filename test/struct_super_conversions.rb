# A super from the program's own to_h, to_a, values, deconstruct or members
# in a Struct or Data class reaches the builtin's conversion of the members,
# as in CRuby, instead of raising NoMethodError (no superclass method).
Point = Struct.new(:x, :y) do
  def to_h = super.merge(kind: :point)
  def to_a = super + [:extra]
  def values = super.reverse
  def deconstruct = super.map { |v| v * 10 }
end
pt = Point.new(1, 2.5)
p pt.to_h
p pt.to_a
p pt.values
p pt.deconstruct
case pt
in [a, b] then p [a, b]
end

class Point
  def members = super.reverse
end
p pt.members

Named = Struct.new(:name, :tags, keyword_init: true) do
  def to_h
    h = super()
    h[:tags] = h[:tags].join(",")
    h
  end
end
p Named.new(name: "n", tags: %w[a b]).to_h

Maybe = Struct.new(:a, :b) do
  def to_h = super.compact
end
p Maybe.new(1, nil).to_h

D = Data.define(:a, :b) do
  def to_h = super.transform_values { |v| v.to_s }
  def members = super + [:c]
end
p D.new(a: 1, b: :x).to_h
p D.new(a: 1, b: :x).members

class Sub < Point
  def to_h = super.merge(sub: true)
end
p Sub.new(3, 4).to_h
