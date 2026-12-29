# A class reopened with its superclass written through a constant that holds
# that class (`T = S`, then `class C < T`) names the same superclass: CRuby
# raises no superclass mismatch.
class S; def initialize(*); end; end
class U; def initialize(*); end; end
T = S
V = U
W = T
class C < S; end
begin
  class C < V; def x = 1; end
rescue TypeError => e
  puts "mismatch: #{e.message}"
end
class C < W; def y = 2; end
p C.new.respond_to?(:x), C.new.respond_to?(:y), C.superclass

module M; Q = U; end
class D < U; end
class D < M::Q; def z = 3; end
p D.new.z

St = Struct.new(:a)
Al = St
class E < St; end
begin
  class E < Al; def twice = a * 2; end
rescue TypeError
  puts "mismatch"
end
p E.new(4).twice, E.new(1).respond_to?(:twice)

Dt = Data.define(:v)
Dl = Dt
class G < Dt; end
class G < Dl; def w = v + 1; end
p G.new(v: 1).w
