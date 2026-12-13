# The nearest reopening wins, including for its descendants.
class StandardError; def badge = 1; end
class RuntimeError; def badge = 2; end
class TypeError; def badge = 3; end
class IOError; def badge = 4; end
class KeyError; def badge = 5; end
class IndexError; def badge = 6; end
class NameError; def badge = 7; end
class NoMethodError; def badge = 8; end
class ZeroDivisionError; def badge = 9; end
class Child < ZeroDivisionError; end

p (raise ZeroDivisionError rescue $!).badge
p (raise Child rescue $!).badge
p (raise RangeError rescue $!).badge
