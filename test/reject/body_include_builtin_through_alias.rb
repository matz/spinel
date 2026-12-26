# A constant that holds a builtin module: the same as naming it.
MOD = Comparable
class K
  def self.setup = include(MOD)
  def <=>(o) = 0
end
K.setup
p K.new == K.new
