# A block argument at top level before its class's to_proc def: a
# method_missing of the program's answers the conversion, and one that
# calls super answers none (TypeError). Each later line runs after the def.
class Mm
  def method_missing(n, *a) = (n == :to_proc ? proc { |x| x * 7 } : super)
  def respond_to_missing?(n, p = false) = n == :to_proc || super
end
class Up
  def method_missing(n, *a) = super
end

p(([2].map(&Mm.new) rescue $!.message))
p(([2].map(&Up.new) rescue $!.message))
class Mm
  def to_proc = proc { |x| x * 2 }
end
class Up
  def to_proc = proc { |x| x * 3 }
end
p [2].map(&Mm.new)
p [2].map(&Up.new)
