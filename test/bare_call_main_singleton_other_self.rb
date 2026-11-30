# A method of main's singleton (`def self.m` at the top level) answers a bare
# call on main alone: in a program class's method self is never main, so
# the call raises there, or reaches the class's own method.
def self.zz(*a) = [:main_s, a.size]
def t
  p(yield)
rescue StandardError => e
  p [e.class, e.message]
end
class P
  def gz = zz(1)
  def self.cz = zz
end
class A < P
  def zz(*a) = :a_zz
end
p zz(1)
t { P.new.gz }
t { A.new.gz }
t { P.cz }
