# one include of two modules; the first one's def answers
module M
  def <=>(o) = 3
end
module N
end
class Object
  include M, N
end
p true <=> true
p nil <=> nil
p true <=> false
