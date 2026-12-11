# A default that writes a local the body reads runs in the method; an omitted
# argument is told by identity, so an argument with its own == is not asked
class Bad
  def ==(o) = raise("== called")
end
def pre(a = (seen = true)) = [a.class, seen]
p pre(Bad.new)
p pre
