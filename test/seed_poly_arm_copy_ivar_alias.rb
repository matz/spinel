class Pa
  def take(a)
    @keep = a; @keep << 9
    a.size
  end
end
class Pb
  def take(a) = 0
end
o = ARGV.empty? ? Pa.new : Pb.new
mixed = [1, 2]
mixed << "s" if ARGV.size > 5
r = o.take(mixed)
p r
p mixed
