# #name of an anonymous Struct or Data class held in a boxed slot is nil;
# one a constant names answers that name.
k = Struct.new(:a)
k = 7 if ARGV.size > 99
p k.name
d = Data.define(:a)
d = nil if ARGV.size > 99
p d.name
S = Struct.new(:b)
s = S
s = 7 if ARGV.size > 99
p s.name
p k.new(1).class.name
