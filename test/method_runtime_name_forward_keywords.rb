# A candidate with keywords, defined before the class whose candidate of the
# same name takes `...`: the program compiles all the same.
module Concern
end

class Keyed
  def forward(a, b: 1) = "keyed #{a} #{b}"
end

class Proxy
  def initialize(target) = @target = target
  def forward(...) = @target.__send__(...)
end

def method_on(object, name) = object.method(name)

p method_on(Concern, :name).call
p Proxy.new(1).forward(:succ)
p method_on(Proxy.new(1), :forward).name
