# An operator write on an @ivar that took a joined value back out of an
# Array: the operator is the object's own, not one of the joined class.
class Coin
  def initialize(n) = @n = n
  def name = "coin#{@n}"
  def n = @n
end
class Gold < Coin
  def +(k) = Gold.new(@n + k)
end
class Silver < Coin
  def +(k) = Silver.new(@n + k * 10)
end
def pick(i) = i.odd? ? Gold.new(i) : Silver.new(i)
class Purse
  def initialize(i) = @c = [pick(i)].max_by(&:n)
  def bump
    @c += 1
    @c.name
  end
end
puts Purse.new(1).bump, Purse.new(2).bump
