class Time
  def +(o) = raise("Time#+ reopened")
  def -(o) = raise("Time#- reopened")
  def %(o) = raise("Time#% reopened")
end
class Child < Time
  def +(o) = Time.at(7)
  def -(o) = Time.at(8)
  def %(o) = Time.at(9)
end
p [Child.at(1), 0].reduce(:+).to_i
p [Child.at(1), 0].reduce(:-).to_i
p [Child.at(1), 0].reduce(:%).to_i
x = [Child.at(1), 0]
p (x[0] + x[1]).to_i
p (x[0] - x[1]).to_i
p (x[0] % x[1]).to_i
