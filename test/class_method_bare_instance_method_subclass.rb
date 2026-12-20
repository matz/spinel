# A bare `instance_method(:ser)` in a class method finds the calling
# class's `ser`: a subclass defined under `if`, one whose class method
# comes from an extended module, and a class value held in a variable.
class V
  def self.own = instance_method(:ser).owner
  def ser = 1
end
if ARGV.empty? then class Sub < V
  def ser = 2
end end
p Sub.own
p V.own
[V, Sub].each { |k| p k.own }

module CM
  def own = instance_method(:ser).owner
  def run_ser = self.instance_method(:ser).bind(new).call
end
class W
  extend CM
  def ser = 1
end
class WSub < W
  def ser = 2
end
class WPlain < W; end
p WSub.own, WPlain.own, W.own
p WSub.run_ser, WPlain.run_ser
[W, WSub, WPlain].each { |k| p k.own }
