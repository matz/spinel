module Store
  Lookup = Hash
end
H = Store::Lookup
class Class
  def new(*) = :inherited
end
p H.new(8)
p Store::Lookup.new(8)
p Hash.new(8)
