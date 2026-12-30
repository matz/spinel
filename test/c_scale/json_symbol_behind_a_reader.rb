# c-scale: 1.1
# The same proc of json's, reached by a Symbol a class of the program keeps
# in an instance variable and answers from a [] of its own (2.46).
require "json"
class Opt
  def initialize(h) = @h = h
  def [](k) = @h[k]
end
o = Opt.new({ n: "succ" })
o = Opt.new({ n: :succ }) #+
p o[:n]
puts JSON.generate([1])
