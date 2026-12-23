# spinel: reject-unsupported: here it is the receiver of `kw`, whose arguments may extend it as they are evaluated
# The mark would be asked for ahead of the keyword that sets it.
module M
  def kw(k: 0) = k
end
class C
  def initialize = @h = {}
  def act
    @h.extend(M)
    1
  end
  def run = @h.kw(k: act)
end
p C.new.run
