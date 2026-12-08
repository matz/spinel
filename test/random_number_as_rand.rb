# Random::Formatter#random_number on Random and a Random, where it is rand
p Random.random_number.is_a?(Float)
p Random.random_number(10).is_a?(Integer)
r = Random.new(1)
p r.random_number.is_a?(Float)
p r.send(:random_number, 5).is_a?(Integer)
x = Random.new(3)
p x.random_number(20) == Random.new(3).rand(20)
