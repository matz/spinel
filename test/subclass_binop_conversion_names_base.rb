# A boxed Array or String subclass receiver given an operand its operator
# cannot convert: the TypeError names Array or String, the conversion's.
class SubA < Array; end
class SubS < String; end
x = SubA[1, 2]
p((x - nil rescue $!.message))
p((x + 1 rescue $!.message))
p((x & :a rescue $!.message))
s = SubS.new("ab")
p((s + nil rescue $!.message))
p((s + 1 rescue $!.message))
x = 0.1r if ARGV.size > 99
s = 1 if ARGV.size > 99
