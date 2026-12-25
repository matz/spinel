# String#scrub! with a block writes only where it replaced a byte: a valid
# String, frozen or not, is answered as it is.
f = "fine".freeze
p f.scrub! { |b| b }, f.scrub!, f.scrub!("x")
g = "b\xffc".freeze
begin; g.scrub! { |b| "?" }; rescue => e; p e.class, e.message; end
begin; g.scrub!; rescue => e; p e.class; end
h = +"b\xffc"
p h.scrub! { |b| "<#{b.bytes[0]}>" }, h
k = +"ok"
p k.scrub! { |b| "z" }.equal?(k)
def bx(v) = [v, 1][0]
p bx("fine".freeze).scrub! { |b| b }
begin; bx("b\xff".freeze).scrub! { |b| b }; rescue => e; p e.class; end
class SS < String; end
p SS.new("q").freeze.scrub! { 1 }
