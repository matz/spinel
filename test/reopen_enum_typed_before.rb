# a typed Enumerator asked before the reopening that adds the method
early = [1, 2].each
p((early.nz rescue :no))

class Enumerator
  def nz = :nz
end
p early.nz
