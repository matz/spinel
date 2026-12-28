# spinel: reject-subclass: an implicit conversion of a value of class Range through Range#to_a, which the program redefines, is not supported
# A BEGIN write runs first, and `R = Own` hides it, but the later `R = Range if ...` may run: `class R` may reopen Range.
class Own; end
$VERBOSE = nil
R = Own
BEGIN { R = Range }
R = Range if ARGV.empty?
class R; def to_a = [:own]; end
p [*(1..3)]
