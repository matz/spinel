class Base
  def read = :base
  alias fetch read
end
class Derived < Base
  def read = :derived
end

base = Base.new
child = Derived.new
held = [base].first.method(:read)
direct = base.method(:fetch)
p held == direct, direct.eql?(held), held.hash == direct.hash
p held == held.unbind.bind(base)
rebound = held.unbind.bind(child)
override = child.method(:read)
p rebound == override, override == rebound
p({rebound => 1, override => 2}.size)
p({override => 1, rebound => 2}.size)

before = [base].first.method(:read)
def base.extra = :extra
after = base.method(:read)
p before == after, after.eql?(before), before.hash == after.hash
p({before => 1, after => 2}.size)
