# A pinned value matches by its ===, and Object#=== is rb_equal: the very
# object matches before its == is asked. Here the subject and the pin are
# both read from mixed Arrays, so neither has one static class.
class Never
  def ==(o) = (puts "Never== #{o.class}"; false)
end

nv = Never.new
held = [nv, 1][ARGV.size]
subj = [nv, 1, "s"][ARGV.size]
case subj
in ^held then puts "same object"
else puts "other object"
end

# another object of the class is asked its ==
other = [Never.new, 1][ARGV.size]
case subj
in ^other then puts "matched another"
else puts "another: no match"
end

# as an alternative, and with in
p((subj in 0 | ^held))

# Float#=== is Float#==, so a NaN pin matches no NaN, not even itself
nan = Float::NAN
fsubj = [nan, 1, "s"][ARGV.size]
fpin = [nan, 1][ARGV.size]
case fsubj
in ^fpin then puts "nan matched"
else puts "nan: no match"
end
