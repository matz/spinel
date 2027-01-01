# an include into Object that does not run leaves the builtin's
module M
  def <=>(o) = 3
end
class Object
  include M
end if ARGV.size > 0
p true <=> true
p nil <=> nil
p true <=> false
