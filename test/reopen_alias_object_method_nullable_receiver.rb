# An alias in a reopened Array or Hash of a method the class has from Object
# (dup, frozen?, clone) answers on a receiver that may be nil or another
# class's value, which reaches it by the dispatch on its class.
class Array
  alias orig_dup dup
  alias orig_frozen frozen?
end
class Hash
  alias orig_clone clone
end
def o = yield.orig_dup
p o { (ARGV.size < 100 ? [7, 8] : nil) }
a = [7, 8]
a = nil if ARGV.size > 99
b = a.orig_dup
b << 9
p a, b, a.orig_frozen
p [1].orig_dup
h = {a: 1}
h = nil if ARGV.size > 99
p h.orig_clone
x = [[1], "s"][ARGV.size]
p x.orig_dup
