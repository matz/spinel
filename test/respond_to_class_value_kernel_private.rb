# respond_to?(name, true) on a class value answers Object's private methods,
# Kernel's puts and exit, as on any object, except where the class's
# singleton undefines the name.

class Undone
  class << self
    undef_method :puts
  end
end
class UndoneKid < Undone; end
class Plain; end
module PlainMod; end
p Undone.respond_to?(:puts, true), UndoneKid.respond_to?(:puts, true), Plain.respond_to?(:puts, true)
p PlainMod.respond_to?(:puts, true), String.respond_to?(:exit, true), Plain.respond_to?(:puts)
n = [:puts, :exit][ARGV.size]
p Undone.respond_to?(n, true), UndoneKid.respond_to?(n, true), Plain.respond_to?(n, true)
p PlainMod.respond_to?(n, true), String.respond_to?(n, true), Plain.respond_to?(n)
x = [Plain, 1][ARGV.size]
p x.respond_to?(n, true), x.respond_to?(n)
class Plain
  def self.t = respond_to?(:puts, true)
  p respond_to?(:puts, true)
end
p Plain.t

def try(o, m) = o.send(m)
p try(Plain.new, :class)
