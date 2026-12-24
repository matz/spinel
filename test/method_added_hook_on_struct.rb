# A method_added hook on Struct or Data runs for a def in a subclass of a
# generated class. (CRuby also calls it for the member accessors.)
class Struct
  def self.method_added(m)
    puts "struct #{m}" if m.start_with?("z")
  end
end
class Data
  def self.method_added(m)
    puts "data #{m}" if m.start_with?("z")
  end
end

X = Struct.new(:a)
class Y < X
  def z = 1
  class_eval "def z2 = 2"
end

class W < Struct.new(:b)
  def zw = 3
end

D = Data.define(:c)
class E < D
  def zd = 4
end

p Y.new(0).z, Y.new(0).z2, W.new(0).zw, E.new(c: 0).zd

P = Struct.new(:p) do
  attr_accessor :zz
end
p P.new(1).p
