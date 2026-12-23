# A class method a later opening takes away: a call through the constant,
# a class held in a value or an element raises, as CRuby's does.
class C; def self.label = :c; end
class D < C; end
class E < C; def self.label = :e; end
p C.label, [C, D, E].map { |k| k.label }
class << C; undef_method :label; end

def try
  p yield
rescue NoMethodError => e
  puts e.message
end
def through(k) = k.label
def sent(k) = k.send(:label)
def asks(k) = k.respond_to?(:label)

try { C.label }
try { D.label }
try { E.label }
try { [C, D].map { |k| k.label } }
try { [E].map { |k| k.label } }
[C, D, E].each { |k| try { k.label } }
[C, D, E].each { |k| try { through(k) } }
[C, D, E].each { |k| try { sent(k) } }
p [C, D, E].map { |k| asks(k) }
p C.respond_to?(:label), D.respond_to?(:label), E.respond_to?(:label)
try { [C, 3].first.label }
try { [C, D].map(&:label) }
h = { a: D }
try { h[:a].label }
k = C
try { k.label }
k = D
try { k.label }

class S; def self.only = 1; end
p S.send(:only)
class << S; undef_method :only; end
begin
  S.send(:only)
rescue NoMethodError => e
  puts e.message
end
n = [:only, :other].first
begin
  S.send(n)
rescue NoMethodError => e
  puts e.message
end

# remove_method after the def, and one that leaves an inherited method
class F; def self.name_of = :f; end
class G < F; def self.name_of = :g; end
p F.name_of, [F, G].map { |c| c.name_of }
class G; class << self; remove_method :name_of; end; end
p G.name_of, [F, G].map { |c| c.name_of }
class F; class << self; remove_method :name_of; end; end
try { F.name_of }
try { G.name_of }
try { [F, G].map { |c| c.name_of } }
try { [G, 3].first.name_of }
begin
  F.name_of
rescue NoMethodError => e
  p e.receiver, e.name
end
class F; def self.name_of = :again; end
p F.name_of, G.name_of, [F, G].map { |c| c.name_of }

# the builtin's behind it, a method_missing, and a module
class H; def self.name = "mine"; end
p H.name
class << H; remove_method :name; end
p H.name, [H].map { |c| c.name }
class I
  def self.tag = 1
  def self.method_missing(n, *a) = [:missing, n]
  def self.respond_to_missing?(*) = true
end
class << I; undef_method :tag; end
p I.tag, [I].map { |c| c.tag }
module M; def self.tag = 1; end
class << M; remove_method :tag; end
try { M.tag }
try { [M].map { |c| c.tag } }

# the raise stands where the method's value stood
class T
  def self.num = 1
  def self.str = "s"
  def self.slot=(v)
    @slot = v
  end
end
try { T.num + 1 }
class << T; undef_method :num, :str, :slot=; end
try { T.num + 1 }
try { T.str + "a" }
try { T.slot = 1 }
try { (T.slot = 2; 3) }
try { 4 }
