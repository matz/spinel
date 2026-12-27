# A splat converts an object by its method_missing where respond_to_missing?, respond_to? or method_missing itself is
# made by define_method, and leaves it alone where the hook says no
class Two
  define_method(:respond_to_missing?) { |name, all| p [name, all]; name == :to_a && all }
  def method_missing(n, *a) = n == :to_a ? [:two] : super
end
class No
  define_method(:respond_to_missing?) { |name, all| false }
  def method_missing(n, *a) = n == :to_a ? [:no] : super
end
class Ask
  define_method(:respond_to?) { |name, all = false| name == :to_a }
  def method_missing(n, *a) = n == :to_a ? [:ask] : super
end
class Made
  define_method(:method_missing) { |n, *a| n == :to_a ? [:made] : raise(NoMethodError, "no #{n}") }
  def respond_to_missing?(name, all) = name == :to_a
end
class Sub < Two
end
def show(*a) = p(a.map { |x| x.is_a?(Symbol) ? x : x.class })
show(*Two.new)
show(*No.new)
show(*Ask.new)
show(*Made.new)
show(*Sub.new)
x = Two.new
p [0, *x].size
