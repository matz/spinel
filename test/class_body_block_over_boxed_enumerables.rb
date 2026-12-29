# A block of a class body run over a boxed value one of several Enumerable classes may be: its bare
# calls stay the class's own in each copy of the call.
def nm(s) = s + ""
def t(l)
  r = yield
  puts "#{l} #{r.inspect}"
rescue NotImplementedError, StandardError => e
  puts "#{l} #{e.class}: #{e.message}"
end
class E1; include Enumerable; def each; yield 1; yield 2; end; end
class E2; include Enumerable; def each; yield 3; yield 4; end; end
class E3; include Enumerable; def each; yield 5; yield 6; end; end
def pick(i) = [["b", "c"], E1.new, E2.new, {a: 1}, E3.new][i]
module Doc
  OT = pick(ARGV.size)
  O2 = pick(ARGV.size + 1)
  O3 = pick(ARGV.size + 2)
  O4 = pick(ARGV.size + 4)
  def self.ds(d) = { "x" => d }
  C = [*OT.map { |o| ds(o) }]
  D = O2.map { |o| ds(o) }
  E = O3.map do |o| { "then" => ds(o) } end
  F = O4.select { |o| ds(o).size > 0 }
  G = [OT, O2, O3, O4].map { |l| l.map { |o| [ds(o), name] } }
end
p Doc::C, Doc::D, Doc::E, Doc::F, Doc::G
class Kl
  def self.k(d) = [self, d]
  def self.run(l) = l.map { |o| k(o) }
  def i(d) = [:i, d]
  def go(l) = l.map { |o| i(o) }
end
class Kl2 < Kl; end
4.times { |j| p Kl2.run(pick(j)), Kl.new.go(pick(j)) }
