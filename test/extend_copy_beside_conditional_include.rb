# A class that extends a module and also includes one under a condition:
# the include gives the class's instances the module, so a class method
# call made before a later `def C.v` still finds the extended module's v.
module M
  def v = 1
end
class C
  extend M
  include M if ARGV.size > 99
  def self.t = v
end
puts C.t
def C.v = 2
puts C.t

module N
  def w = 3
end
class D
  prepend N if ARGV.size > 99
  extend N
  def self.t = w
end
class E < D
  include N if ARGV.empty?
  def self.u = w
end
puts D.t, E.u
def D.w = 4
puts D.t, E.u

