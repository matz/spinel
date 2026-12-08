# A splat into String#squeeze, #squeeze! and #delete! in a program with a
# method of the same name that takes a rest parameter.
class Sq
  def squeeze(*args)
    (+"foo").squeeze(*args)
  end

  def squeeze!(*args) = (+"aaab").squeeze!(*args)
  def delete!(*args) = (+"hello").delete!(*args)
end

class Many
  def squeeze(*args) = args.size
  def delete!(*args) = args
end

s = Sq.new
p s.squeeze, s.squeeze("o"), s.squeeze("a-z", "^f")
p s.squeeze!, s.squeeze!("b")
p s.delete!("l"), s.delete!("l", "lo"), s.delete!("z")
begin
  s.delete!
rescue ArgumentError => e
  p e.message
end
begin
  s.squeeze(1)
rescue TypeError => e
  p e.message
end

def fw(o, *a) = o.squeeze(*a)
p fw("aabb"), fw("aabb", "a"), fw(Many.new, 1, 2, 3), fw(Many.new)
p fw(Many.new, 1, 2, 3, 4, 5, 6, 7, 8, 9)
[Many.new, "xxyy", Sq.new].each { |x| p x.squeeze("x") }

def fd(o, *a) = o.delete!(*a)
p fd(+"hello", "l"), fd(Many.new, 1, 2)
