# A superclass written as a path to a constant that aliases an exception class
# makes an exception class, through a chain of aliases too.
module M
  Obj = ArgumentError
  Obj2 = Obj
  module N
    Deep = Obj2
  end
end

class Held
  Err = IOError
end

class E < M::Obj; end
class F < M::N::Deep; end
class G < F; end
class H < Held::Err; end
class R < ::M::Obj2; end

begin
  raise E
rescue E => e
  p e
end

begin
  raise E, "boom"
rescue ArgumentError => e
  p e.message, e.is_a?(M::Obj), e.is_a?(StandardError), e.class.superclass
end

begin
  raise G, "deep"
rescue M::Obj => e
  p e.class, e.message, G.superclass, F.superclass
end

begin
  raise H, "held"
rescue IOError => e
  p e
end

r = R.new("made")
p r.message, r.full_message(highlight: false).lines.size > 0
p((begin; raise r; rescue => x; x.class; end))
