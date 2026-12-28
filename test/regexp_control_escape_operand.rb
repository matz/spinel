# The byte after \c or \C- belongs to the escape: under /x, \c# is a control
# character and starts no comment, and \c( opens no group.
r = Regexp.new("\\c#a # comment", Regexp::EXTENDED)
p(r.match?("\x03a"), r.match?("\x03"))
p(Regexp.new("(?x) \\C-# b").match?("\x03b"), Regexp.new("\\c[ [#] c # d", Regexp::EXTENDED).match?("\e#c"))
p(Regexp.new("(?x: \\c( a ) # b").match?("\x08a # b"), Regexp.new("(?x: \\c( a ) # b").match?("\x08a"))
