# A Random method a mixin or an alias gives ahead of a plain def of it runs
# on a call before that def.
module M
  def nz = :nz
end
class Random
  include M
  def base = :al
  alias other base
end
x = Random.new(1)
p x.nz, x.other
class Random
  def nz = :nz
  def other = :al
end
p x.nz, x.other
