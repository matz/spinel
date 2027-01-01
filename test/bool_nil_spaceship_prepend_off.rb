# ...and so does a prepend that does not run
module M
  def <=>(o) = 3
end
class Object
  prepend M
end if ARGV.size > 0
p true <=> true
p nil <=> nil
p true <=> false
