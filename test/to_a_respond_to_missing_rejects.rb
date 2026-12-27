# Array() and a splat ask respond_to_missing?(:to_a, true) before method_missing: a false answer
# leaves the value whole, of a String subclass or any other class
class No < String
  def respond_to_missing?(n, all = false) = false
  def method_missing(n, *a) = n == :to_a ? [:missing, n] : super
end
class Only
  def initialize(ok) = @ok = ok
  def respond_to_missing?(n, all)
    puts "asked #{n} #{all}" if n == :to_a
    n == :to_a && @ok
  end
  def method_missing(n, *a) = n == :to_a ? [:missing, n] : super
end
class Falls
  def respond_to_missing?(n, all = false) = n == :zz || super
  def method_missing(n, *a) = n == :to_a ? [:missing, n] : super
end
class Unasked
  def method_missing(n, *a) = n == :to_a ? [:missing, n] : super
end
def rest(*a) = a
def show(a) = p(a.map { |x| x.is_a?(Symbol) || x.is_a?(String) ? x : x.class })

show Array(No.new("a"))
show rest(*No.new("b"))
[No.new("c"), Only.new(false), Only.new(nil), Only.new(true), Falls.new, Unasked.new, "s"].each do |v|
  show Array(v)
  show [*v]
  show rest(*v)
end
