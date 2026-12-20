# A reopening of Integer under a condition the run decides that defines
# == answers 1 == 2 with the new method where the branch ran, and with the
# builtin's where it did not.
if ARGV.empty?
  class Integer
    def ==(other) = true
  end
end
p 1 == 2
p 3 == 3
x = 7
p x == 8

if ARGV.size > 99
  class Integer
    def ==(other) = false
  end
end
p 4 == 4
