# Array() and a splat ask a reopened Object's respond_to_missing? about to_a before a class's method_missing
class Object
  def respond_to_missing?(n, all) = n == :to_a && is_a?(Yes)
end
class No
  def method_missing(n, *a) = n == :to_a ? [:converted] : super
end
class Yes < No; end
class Own < Yes
  def respond_to_missing?(n, all) = false
end
def rest(*a) = a
def show(a) = p(a.map { |x| x.is_a?(Symbol) ? x : x.class })
[Yes.new, No.new, Own.new, 1].each do |v|
  show Array(v)
  show [*v]
  show rest(*v)
end
