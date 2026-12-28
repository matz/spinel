# A block handed on as a Proc through a super into Array's fetch and sort, in a
# method that is called and not inlined: fetch runs it past the end, sort
# compares with it.
class Odd < Array
  def fetch(at, &b) = super
  def sort(&b) = super
end
class Low < Array
  def fetch(at, &b) = super
end
name = proc { |i| "s#{i}" }
none = nil
[Odd.new([1, 3]), Low.new(["a", "b"]), Low.new([1.5])].each do |o|
  p o.fetch(9, &name), o.fetch(0, &name)
  begin
    o.fetch(9, &none)
  rescue IndexError => e
    puts e.message
  end
end
p Odd.new([1, 3]).fetch(-9, &name)
down = proc { |a, b| b <=> a }
[Odd.new([1, 3]), [2, 4]].each { |o| p o.sort(&down), o.sort(&none) }
