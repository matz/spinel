# An own method list in a class builder's block (Struct.new, Class.new,
# Data.define) lists the class the builder makes; it leaves the other
# lists of the program reading the version cells, so a class body's list
# before a later reopening does not show the reopening's methods.
class K
  def a = 1
  p instance_methods(false).sort
  S = Struct.new(:x) do
    def sm = 1
    p instance_methods(false).sort
  end
  C = Class.new do
    def cm = 1
    attr_accessor :ac
    alias_method :cm2, :cm
    p instance_methods(false).sort
    p method_defined?(:cm3)
  end
  D = Data.define(:v) do
    def dm = 1
    p instance_methods(false).sort
  end
  [1].each { p instance_methods(false).sort }
end
class K
  def bq = 2
end
p K.instance_methods(false).sort, K::C.instance_methods(false).sort, K::C.new.cm2
