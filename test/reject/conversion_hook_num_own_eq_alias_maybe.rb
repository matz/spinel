# spinel: reject-subclass: comparing a value of class Integer, which a class header that names a constant alias may give its own ==, is not supported
# `class R` reopens Integer or Float, whichever R holds: Integer's own == may run or not.
$VERBOSE = nil
R = Integer
R = Float if ARGV.size > 0
class R; def ==(o) = true; end
p 1 == "x"
