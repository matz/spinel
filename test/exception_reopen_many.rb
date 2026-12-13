# The ninth reopening must take part in lookup, argument binding and
# the join of return types. An unrelated exception still has no badge.
class ArgumentError; def badge(x) = 1; end
class RuntimeError; def badge(x) = 2; end
class TypeError; def badge(x) = 3; end
class IOError; def badge(x) = 4; end
class KeyError; def badge(x) = 5; end
class IndexError; def badge(x) = 6; end
class NameError; def badge(x) = 7; end
class NoMethodError; def badge(x) = 8; end
class ZeroDivisionError; def badge(x) = [x, :last]; end

def check(e)
  p e.respond_to?(:badge)
  p e.badge(:test)
rescue NoMethodError
  puts :missing
end

check((raise ArgumentError rescue $!))
check((raise ZeroDivisionError rescue $!))
check((raise RangeError rescue $!))
