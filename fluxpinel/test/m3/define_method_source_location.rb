# source_location of a method that define_method makes: its block
class A
  define_method(:a) { 1 }
  define_method(:b) do |x|
    x
  end
  body = proc { 3 }

  define_method(:c, &body)
  define_method(:d, lambda { 4 })
  define_method :e, instance_method(:a)
  def f = 5
  define_method(:g, instance_method(:f))
  alias h b
  define_method(:sym, &:to_s)
  %w[x y].each { |n| define_method("dyn_#{n}") { n } }
  define_singleton_method(:s) { 6 }
end
class B < A; end

def loc(m) = m.source_location&.then { |path, line| [path == __FILE__, line] }
%i[a b c d e f g h sym dyn_x dyn_y].each do |n|
  p [n, loc(A.instance_method(n)), loc(B.new.method(n)), loc(A.new.method(n).unbind)]
end
p loc(A.method(:s))

o = Object.new
o.define_singleton_method(:t) { 7 }
p loc(o.method(:t))
