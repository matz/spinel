# the respond_to_missing? that Array() and a splat ask about to_a is called with two arguments, whatever parameters it has
module Mm
  def method_missing(n, *a) = n == :to_a ? [:converted] : super
end
class Rest < String
  include Mm
  def respond_to_missing?(*args)
    p args if args[0] == :to_a
    false
  end
end
class NameRest
  include Mm
  def respond_to_missing?(n, *rest)
    p [n, rest] if n == :to_a
    n == :to_a
  end
end
class TwoRest
  include Mm
  def respond_to_missing?(n, all, *rest) = n == :to_a && !rest.empty?
end
class Blk
  include Mm
  def respond_to_missing?(n, all = false, &b) = b ? true : false
end
class One
  include Mm
  def respond_to_missing?(n) = puts("not run")
end
class Three
  include Mm
  def respond_to_missing?(n, all, more) = puts("not run")
end
def rest(*a) = a
def show = p(yield.map { |x| x.is_a?(Symbol) || x.is_a?(String) ? x : x.class })

[Rest.new("r"), NameRest.new, TwoRest.new, Blk.new, 1].each do |v|
  show { Array(v) }
  show { [*v] }
  show { rest(*v) }
end
[One.new, Three.new].each do |v|
  begin
    Array(v)
  rescue ArgumentError => e
    puts e.message
  end
end
