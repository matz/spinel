# A dispatcher that sends a computed name with two arguments in an instance
# method (`send(@names[type], el, indent)`) writes no constant, so the
# constants a class-body macro's block reads (Hash here) are the ones they
# are named for, and the macro is run.
class McrsConv
  def initialize
    @names = Hash.new { |h, k| h[k] = :"conv_#{k}" }
  end
  def conv(type, el, indent) = send(@names[type], el, indent)
  def conv_a(el, indent) = "a#{el}#{indent}"
  def conv_b(el, indent) = "b#{el}#{indent}"
end

module McrsMaker
  def table(name)
    define_method(name) { |k| (@t ||= Hash.new)[[name, k]] }
    define_method("add_#{name}".intern) { |k, v| (@t ||= Hash.new)[[name, k]] = v }
  end
end

class McrsTools
  extend McrsMaker
  table(:pen)
  table(:ink)
end

c = McrsConv.new
puts c.conv(:a, 1, 2), c.conv(:b, 3, 4)
t = McrsTools.new
t.add_pen(:a, 5)
t.add_ink(:a, 6)
p t.pen(:a), t.ink(:a), t.pen(:b)
