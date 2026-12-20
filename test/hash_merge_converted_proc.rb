class Src
  def to_hash
    {"x" => 2}
  end
end
h = {"x" => 1}
resolver = ->(k, old, val) { "changed" }
p h.update(Src.new, &resolver)
