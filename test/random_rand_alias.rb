# a wrapper over Random.rand and Random.srand calls the builtin through an alias
class << Random
  alias_method :rand_without, :rand
  alias_method :srand_without, :srand
  def rand(*a) = rand_without(*a)
  def srand(n) = srand_without(n)
  def die = rand_without(1..6)
end
x = Random.rand
p x.class, x < 1, Random.rand(1), Random.rand(5..5), Random.rand_without(1), Random.die.between?(1, 6)
Random.srand(5)
p Random.srand(7)
begin
  Random.rand(1, 2)
rescue ArgumentError => e
  puts e.message
end

class Plain
  def self.draw(*a) = Random.rand(*a)
end
p Plain.draw(1), Plain.draw.class, Plain.draw(9..9)
# an empty splat at the top level is the call with no argument
none = []
p Random.rand_without(*none).class, Random.rand_without(*none) < 1
