# spinel: rbs-seed-run
# A general-Array seed on a parameter the method pushes into widens the
# caller's Array where it is built, as no seed does: a converted copy would
# lose the mutation of an Array the caller still holds (#4480, #6514).
Box = Struct.new(:a)
module SeedArrayMutation
  def self.add(out)
    out << "z"
  end
end
src = [1, 2]
x = Box.new(src).a
SeedArrayMutation.add(x)
p src, x
