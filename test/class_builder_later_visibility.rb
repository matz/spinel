# A visibility word in a later body of a class made by Class.new, Struct.new
# or Data.define closes the method from there on, not for the calls before.
P = Class.new do
  def show = 5
  def tell = 6
end
x = P.new
p P.new.show, x.tell
class P
  private :show
  protected :tell
end
p((P.new.show rescue $!.message), (x.tell rescue $!.message))

S = Struct.new(:a) do
  def show = "<#{a}>"
end
p S.new(1).show
class S
  private :show
  def call = show
end
p((S.new(1).show rescue $!.message), S.new(2).call)

D = Data.define(:a) do
  private def hid = a
  def both = [a, hid]
end
p((D.new(a: 1).hid rescue $!.message), D.new(a: 1).both)
class D
  public :hid
  private :both
end
p D.new(a: 1).hid, (D.new(a: 1).both rescue $!.message)
