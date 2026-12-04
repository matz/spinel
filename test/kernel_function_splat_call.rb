class Pt
  def initialize(x) = @x = x
  def show = "pt#{@x}"
end
a = [:t, Pt.new(1)]
p catch(:t) { throw(*a); :no }.show
b = [:u]
p catch(:u) { throw(*b); :no }
begin
  raise(*[ArgumentError, "bad"])
rescue ArgumentError => e
  p e.message
end
begin
  r = [RuntimeError]
  raise(*r)
rescue => e
  p e.class
end
srand(*[4])
p rand(*[10]).is_a?(Integer)
p sleep(*[0])
begin
  throw(*[])
rescue ArgumentError => e
  p e.message
end
def w(*r) = throw(*r)
p catch(:w) { w(:w, 7); 0 }
def call_it(m, *a) = m.call(*a)
p catch(:t) { call_it(method(:throw), :t, Pt.new(2)); :no }.show
begin
  call_it(method(:raise), ArgumentError, "deep")
rescue ArgumentError => e
  p e.message
end
srand(5)
p call_it(method(:rand), 10).is_a?(Integer)
p call_it(method(:format), "%d", 3)
