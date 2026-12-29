# const_set of a name only the run gives, through a class method and on a constant: const_get,
# const_defined? and constants see it, by the lookup order of the class and its ancestors.
module Reg
  def self.add(name, v) = const_set(name, v)
  def self.get(n) = const_get(n)
  def self.has?(n) = const_defined?(n)
end
class Json; def run = "json"; end
class Yaml; def run = "yaml"; end
def nm(i) = "Plug#{i}"
Reg.add(nm(1), Json)
Reg.add(nm(2).to_sym, Yaml)
Reg.add(nm(3), 42)
Reg.add(nm(4), [1, 2])
Reg.add(nm(5), "str")
p Reg.has?(nm(1)), Reg.has?(nm(9))
p Reg.get(nm(1)).new.run, Reg.get(nm(2)).new.run
p Reg.get(nm(3)) + 1, Reg.get(nm(4)), Reg.get(nm(5)).upcase
p Reg.constants.sort
p Reg.constants(false).size
begin
  Reg.get(nm(9))
rescue NameError => e
  p e.class, e.message, e.receiver
end
class Base
  A = 1
  def self.reg(n, v) = const_set(n, v)
  def self.look(n) = const_get(n)
end
class Kid < Base; end
module Mix; end
class Kid2 < Base; include Mix; end
def st(s) = s + ""
Kid.reg(st("Own"), :kid)
Base.reg(st("Up"), :base)
Mix.const_set(st("Mixed"), :mix)
p Kid.look(st("Own")), Kid.look(st("Up")), Kid2.look(st("Up")), Kid2.look(st("Mixed")), Kid2.look(st("A"))
begin
  Base.look(st("Own"))
rescue NameError => e
  puts e.message
end
begin
  Kid2.look(st("Own"))
rescue NameError => e
  puts e.message
end
p Kid.constants.sort, Kid.constants(false), Kid2.constants.sort, Base.constants.sort
p Kid.const_defined?(st("Up")), Kid.const_get(st("Own"), false)
begin
  Kid.const_get(st("Up"), false)
rescue NameError => e
  puts e.message
end
Object.const_set(st("Topper"), 9)
p Object.const_get(st("Topper")), Kid.look(st("Topper")), Mix.const_get(st("Topper"))
p Object.const_defined?(st("Topper")), Kid.constants.include?(:Topper)
module Mo; A = 1; end
class Up; U = 1; end
class Lo < Up; L = 2; end
def q(k, n, f) = k == 0 ? Mo.const_defined?(n, f) : Lo.const_defined?(n, f)
Mo.const_set(st("Rt"), 1)
Up.const_set(st("Ru"), 1)
Object.const_set(st("Ro"), 1)
%w[A Rt Ro U String Nope].each { |n| p [n, Mo.const_defined?(n), Mo.const_defined?(n, false), Mo.const_defined?(n, true), q(0, n, false), q(0, n, true)] }
%w[L U Rt Ru Ro String Nope].each { |n| p [n, Lo.const_defined?(n), Lo.const_defined?(n, false), Lo.const_defined?(n, true), q(1, n, false), q(1, n, true)] }
%w[L U Ru Ro].each { |n| p((Lo.const_get(n, false) rescue :none), Lo.const_get(n, true)) }
