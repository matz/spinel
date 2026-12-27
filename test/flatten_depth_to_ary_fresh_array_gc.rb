# The Array a to_ary makes is held while flatten(n) converts its elements.
class P
  def to_ary
    GC.start
    300.times { |i| "x#{i}" * 3 }
    nil
  end
end
class H < Hash
  def to_ary = [P.new, "k#{size}", P.new, "z#{size}"]
end
r = [H.new, 0].flatten(2)
p r.size, r[1], r[3], r[4]
r = [H.new, 0].flatten
p r.size, r[1], r[3]
