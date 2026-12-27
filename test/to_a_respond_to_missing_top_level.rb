# Array() and a splat ask a top-level respond_to_missing?, Object's private method, about to_a before a class's method_missing
def respond_to_missing?(n, all = false)
  puts "asked #{all}" if n == :to_a
  n == :to_a && $yes
end
class C
  def method_missing(n, *a) = n == :to_a ? [:converted] : super
end
def rest(*a) = a
def show(a) = p(a.map { |x| x.is_a?(Symbol) ? x : x.class })
[false, true].each do |yes|
  $yes = yes
  [C.new, C.new].each do |v|
    show Array(v)
    show [*v]
    show rest(*v)
  end
end
