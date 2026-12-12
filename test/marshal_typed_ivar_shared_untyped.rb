# spinel: not-cruby -- an ivar of one element type takes a typed copy of the loaded container, so one also held by an untyped ivar is refused
# A container held both by an ivar typed as an Array of one element kind
# and by an untyped ivar would load as two objects where CRuby has one:
# the load raises a TypeError instead of answering with the two apart.
class Pair
  attr_accessor :a, :p
  def initialize(x)
    @a = [1, 2]
    @p = x ? @a : "s"
  end
end
p Marshal.load(Marshal.dump(Pair.new(false))).a
begin
  Marshal.load(Marshal.dump(Pair.new(true)))
  puts "loaded"
rescue TypeError => e
  puts e.class
end
