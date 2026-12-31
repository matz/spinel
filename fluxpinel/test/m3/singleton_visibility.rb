class Hidden
  private :singleton_class, :singleton_methods
  def inside
    p singleton_class.instance_of?(Class), singleton_methods(false)
  end
end
h = Hidden.new
def h.one = 1
h.inside
p h.respond_to?(:singleton_class), h.send(:singleton_methods)
class Hidden
  public :singleton_class, :singleton_methods
end
p h.singleton_class == h.send(:singleton_class), h.singleton_methods

class Wrapped
  def singleton_class = [:wrapped, super.class]
  def singleton_methods(*) = [:wrapped, super]
end
w = Wrapped.new
def w.two = 2
p w.singleton_class, w.singleton_methods(false)
begin
  h.singleton_class(1)
rescue ArgumentError => e
  p e.message
end
begin
  w.singleton_methods(false, true)
rescue ArgumentError => e
  p e.message
end
