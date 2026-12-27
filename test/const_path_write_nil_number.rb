# `K::X = v` and const_set keep the nil of an Integer or Float v

module K; end
K::A = [1, 2].find { |x| x > 5 }
p K::A
p K::A.nil?
K::B = [1.5].find { |x| x > 5 }
p K::B
K.const_set(:C, [1, 2].find { |x| x > 5 })
p K::C
p K.const_get(:C)
Object.const_set(:D, [1].find { |x| x > 5 })
p D
K::E = [7].find { |x| x > 5 }
p K::E + 1
F = K::A
p F

# a method, lambda, block or reader that answers a nested constant keeps the nil
module N; NI = [1].find { |x| x > 5 }; NF = [1.5].find { |x| x > 5 }; end
def rd = N::NI
v = rd
p v, v.nil?, rd.nil?
f = -> { N::NF }
p f.call, f.call.nil?, [1].map { N::NI }
module N; def self.m = NF; end
p N.m, N.m.nil?
class Rd; attr_reader :a; def initialize = @a = N::NI; end
p Rd.new.a
module P; end
P::Q = [1].find { |x| x > 5 }
P.const_set(:R, [1.5].find { |x| x > 5 })
def pq = P::Q
def pr = P::R
w = pr
p pq, pq.nil?, w, w.nil?, -> { P::Q }.call

# a constant written from another of its own name
class Lim
  begin
    MAX = Missing::MAX
  rescue NameError => e
    p e.class
    MAX = 10
  end
end
def lim = Lim::MAX
p lim
