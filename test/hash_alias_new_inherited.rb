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

# A qualified exception and its alias have the same Class method.
E = Errno::EACCES
p E.new
p Errno::EACCES.new
