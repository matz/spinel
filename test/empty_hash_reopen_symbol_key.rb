# An empty {} that receives a reopened Hash method is the general Hash, as an
# empty [] is: the Symbol `:dup` leaves the store's walk to its origins
# unbounded, and the literal had stayed the String-keyed default (#14275).
class Hash
  def dup
    r = super
    r[:dup] = true
    r
  end

  def tagged
    r = dup
    r[:tag] = 1
    r
  end
end

p({}.dup)
p({}.tagged)
