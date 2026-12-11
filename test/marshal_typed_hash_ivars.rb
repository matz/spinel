# A user object whose ivars hold Hashes of a single key and value kind
# (String or Integer keys, Integer or String values) dumps as CRuby writes it
# and loads back with its entries.
class Box
  attr_accessor :si, :ss, :ii, :is
  def initialize
    @si = {"a" => 1, "b" => 2}
    @ss = {"k" => "v"}
    @ii = {1 => 10, 2 => 20}
    @is = {3 => "three"}
  end
end

b = Box.new
p Marshal.dump(b).bytes
r = Marshal.load(Marshal.dump(b))
p r.si, r.ss, r.ii, r.is
r.si["c"] = 3
r.ii[3] = 30
p r.si, r.ii.sum { |k, v| k + v }

b.si = {"z" => 26}
b.ss = {}
b.is = nil
r = Marshal.load(Marshal.dump(b))
p r.si, r.ss, r.is
