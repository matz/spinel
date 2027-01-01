# an Object#<=> behind a condition that does not run leaves the builtin's
class Object
  def <=>(o) = 7
end if ARGV.size > 0
p true <=> true
p nil <=> nil
p true <=> false
p false <=> false
p nil <=> true
