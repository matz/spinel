# A reopened Object's inspect and to_s do not replace the own methods of
# Struct, Data and Exception, which CRuby finds first. A bare Object.new
# uses the reopened methods.
class Object
  def inspect = "LOUD"
  def to_s = "loud"
end
class K; end
S = Struct.new(:y)
D = Data.define(:x)
class Sub < S; end
class Err < StandardError; end
class Deep < Err; end

p K.new
puts K.new
p S.new(1)
p D.new(x: 1)
p Sub.new(2)
puts S.new(1)
puts D.new(x: 1)
p Err.new("m")
puts Err.new("m")
puts Deep.new("d")
puts "#{Err.new("i")}"
p [Err.new("a"), S.new(3)]
p Object.new
puts Object.new
puts "#{Object.new}"
p [Object.new]
# main keeps its own "main"
p self
puts self
puts "#{self}"
