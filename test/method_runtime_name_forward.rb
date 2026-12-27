# A Method captured by a run-time name where a class defines a candidate of the
# name with `...`: the program compiles, and the candidates a splat does bind
# are called through the same capture.
module Concern
end

class Dummy
  def ping(x = 0) = x + 1
  def many(*xs) = "many #{xs.inspect}"
  def opts(a, b: 2) = "opts #{a} #{b}"
end

# (a candidate with keywords, defined before the `...` one)
class Keyed
  def forward(a, b: 1) = "keyed #{a} #{b}"
end

# (a destructured parameter is no `...` list: its name's arm stays as it was)
class One
  def to_s(a) = "one #{a}"
end

class Two
  def to_s((a, b)) = "two #{a} #{b}"
end

class Proxy
  def initialize(target) = @target = target
  def forward(...)
    @target.__send__(...)
  end
  def forward_to(name, ...)
    @target.__send__(name, ...)
  end
end

def method_on(object, name) = object.method(name)

p method_on(Dummy.new, :ping).call
p method_on(Dummy.new, :many).call(1, 2)
p method_on(Dummy.new, :opts).call(3, b: 4)
p Proxy.new(Dummy.new).forward(:ping, 5), Proxy.new(Dummy.new).forward_to(:ping, 6)
p Proxy.new(Dummy.new).send(:forward, :many, 7, 8)
p Proxy.new(Dummy.new).public_send(:forward_to, :opts, 9)
p Proxy.new(proc { |a| "proc #{a}" }).forward(:call, 10)
p method_on(Concern, :name).call
p method_on(Keyed.new, :forward).name
p method_on(Keyed.new, :forward).call(2, b: 3)
p Keyed.new.forward(4, b: 5)
p method_on(One.new, :to_s).call(1)
p method_on(Two.new, :to_s).name
p method_on(Two.new, :to_s).call([3, 4])
