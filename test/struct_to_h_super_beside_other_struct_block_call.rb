# A Struct's to_h that calls super, beside another Struct whose own to_h
# calls to_h with a block on itself: the block cannot reach the first
# Struct's to_h, so its super is Struct#to_h.
Point = Struct.new(:x, :y) do
  def to_h = super.merge(kind: :point)
end
p Point.new(1, 2.5).to_h

Named = Struct.new(:name, :tags, keyword_init: true) do
  def to_h
    to_h { |q| q } if false
    { name: name }
  end
end
p Named.new(name: "n", tags: []).to_h
