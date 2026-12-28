# spinel: reject-subclass: a block argument of class Integer, which a class header that names a constant alias may give its own to_proc, is not supported
# `&5` runs Integer's own to_proc when R holds Integer, else Object's: the conversion stays refused.
$VERBOSE = nil
class Object; def to_proc = proc { |x| "obj #{x}" }; end
R = Integer
R = Float if ARGV.size > 0
class R; def to_proc = proc { |x| "own #{x}" }; end
p [1, 2].map(&5)
