# An empty Hash a method answers through a Method object or a computed send takes keys of any kind.
Data2 = Struct.new(:mod, :ext_data)
Mod = Struct.new(:init, :style_init)
class FD; attr_accessor :n; end
module Fn
  module_function
  def func_init(c, u) = FD.new
  def style_init(_s, _u)
    {}
  end
  def reg = [Mod.new(method(:func_init), method(:style_init)), Mod.new(method(:s_init), nil)]
  def s_init(c, u) = {}
end
def get(mod, i)
  $infos ||= {}
  d = $infos[i]
  unless d
    e = i.zero? ? mod.init.call(1, "u") : mod.style_init&.call(1, "u")
    return nil if e.nil?
    d = Data2.new(mod, e)
    $infos[i] = d
  end
  d.ext_data
end
ms = Fn.reg
data = get(ms[0], 1)
key = ["a", "b"]
if data.key?(key)
  puts "no"
else
  data[key] = FD.new
end
data.each { |(u, n), f| p u, n, f.class }
h = get(ms[1], 0)
h["x"] = 1
h[2] = 3
p h.size, h["x"], h[2]

def empty_one = {}

def empty_two(_n) = {}

x = send([:empty_one, :empty_none][0])
x[[1, 2]] = 3
p x.keys, x.values
y = [method(:empty_two), 1][0].call(1)
y[:a] = 3
y[4] = "b"
p y.keys, y.values
