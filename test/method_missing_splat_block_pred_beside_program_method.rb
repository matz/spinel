# A method_missing forwarding `*args, &block` (and a method forwarding a rest
# and a block) into none?/any?/all? on a value that is a Hash, an Array or an
# object of a class with its own method of the name: the builtin takes the
# block when the list is empty and the pattern when it is not, and the
# class's method takes what it is given.
class Picky
  def none?(*a) = [:picky, a.size]
  def any?(*a) = [:any, a]
end

class Slot
  def initialize(i) = @i = i
  def method_missing(symbol, *args, &block) = @i.public_send(symbol, *args, &block)
  def respond_to_missing?(symbol, include_all = false) = @i.respond_to?(symbol, include_all)
end

def fwd(r, *a, &b) = r.none?(*a, &b)
def lit(r, *a) = r.any?(*a) { |x| x.nil? }

[{ a: 1 }, [1, nil, 3], Picky.new].each do |v|
  s = Slot.new(v)
  p s.none?(Array)
  p s.none? { |k, w| w == 1 }
  p s.none?
  p s.any?(Integer)
  p s.any? { |x| x.nil? }
  p s.any?
  begin
    p s.none?(1, 2)
  rescue ArgumentError => e
    p e.message
  end
  p fwd(v)
  p fwd(v, Hash)
  p fwd(v) { |x| x }
  p lit(v)
  p lit(v, Array)
end
