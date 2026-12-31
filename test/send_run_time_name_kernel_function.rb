# A send of a name the run makes, of a Kernel function the program does not
# write but a method of Enumerable's does, still counts its arguments.
class Synapse
  attr_accessor :prev_weight
  def initialize = (@prev_weight = 0.5)
end
class Neuron
  attr_accessor :outs
  def initialize = (@outs = [])
  def total = outs.reduce(0.0) { |sum, s| sum + s.prev_weight }
end
class Maker
  def neuron = Neuron.new
end
def ask(chars)
  Maker.new.send(chars.reverse.to_sym)
rescue ArgumentError => e
  puts e.message
end
n = ask("noruen")
n.outs << Synapse.new
n.outs << Synapse.new
p n.total
ask("hsaH")
ask("regetnI")
def ask1(chars, arg)
  p Maker.new.send(chars.reverse.to_sym, arg)
rescue TypeError => e
  puts e.message
end
ask1("regetnI", "12")
ask1("hsaH", 5)
