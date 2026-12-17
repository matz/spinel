# public_method_defined? and private_method_defined? with the name in a
# local that may be nil, on a top-level alias of a builtin's method (public
# on Object) and a top-level def (private on Object), asked of Object, a
# class below it, and a module.
alias m2 hash
def helper = 1
class Foo; end
[:m2, :helper, :nope].each do |x|
  n = x
  n = nil if ARGV.size > 99
  [Object, Foo, String, Comparable].each do |k|
    p [x, k, k.public_method_defined?(n), k.private_method_defined?(n), k.method_defined?(n)]
  end
end
