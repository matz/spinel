# a plain include into Object answers
module M
  def <=>(o) = 3
end
class Object
  include M
end
p true <=> true
p nil <=> nil
p true <=> false
