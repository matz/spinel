# An attr_reader only the subclasses define, called on an object held as
# their base (`# @rbs @m: Model`), answers its ivar: a Float every reader
# holds stays a Float (the call was boxed, and so was every local it
# reached), an Integer reader whose ivar may be nil answers its nil, and
# String and object readers, which stay boxed, answer as before.

class Model
end

class Bcf < Model
  attr_reader :w, :n, :name, :link

  def initialize(w)
    @w = w
    @n = 2
    @name = "bcf"
    @link = nil
  end
end

class TLearner < Model
  attr_reader :w, :n, :name, :link

  def initialize(w, n)
    @w = w * 0.5
    @n = n
    @name = "tl"
    @link = Bcf.new(w)
  end
end

class Holder
  # @rbs @m: Model

  attr_reader :m

  def initialize(m) = @m = m
end

def w_sum(hs)
  t = 0.0
  hs.each { |h| t += h.m.w }
  t
end

hs = [Holder.new(Bcf.new(1.5)), Holder.new(TLearner.new(3.0, nil))]
p w_sum(hs)
p hs.map { |h| h.m.name.upcase }
p hs.map { |h| h.m.n }
p hs.map { |h| h.m.n.to_i + 1 }

# a reader whose object ivar is nil in one class answers that nil
hs.each do |h|
  l = h.m.link
  p l.nil?
  p h.m.link.to_s.empty?
  puts l ? l.name : "none"
  begin
    p h.m.link.w
  rescue NoMethodError => e
    p e.name
  end
end

# the base's own object has no such reader
begin
  Holder.new(Model.new).m.w
rescue NoMethodError => e
  p e.name
end
