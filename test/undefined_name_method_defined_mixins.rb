# The method_defined? family asked by a name only the run knows, after an
# undef and a mixin of the name: a prepended module's def is ahead of the
# undef, an included module's undef takes the name from the class, and a
# module included again below the undef gives it back.
module Gives
  def hash = 9
  def foo = 8
  def bar = 7
end
module Takes
  def to_s = "t"
  undef_method :to_s
end
class Inc; include Gives; end
class Under < Inc
  undef_method :foo
end
class Again < Under; include Gives; end
class Taken; include Takes; end
class Ahead
  prepend Gives
  def bar = 0
  undef_method :hash
  undef_method :bar
end
def foo = 1
def ask(k, n) = [k.method_defined?(n), k.private_method_defined?(n)]
[Inc, Under, Again, Taken, Ahead].each { |k| p [k, %w[foo bar hash to_s].map { |n| ask(k, n) }] }
