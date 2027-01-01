# a remove_method the program holds leaves the builtin's
class Object
  def <=>(o) = 7
end
class Object
  remove_method :<=>
end if ARGV.empty?
p true <=> true
p nil <=> nil
p true <=> false
