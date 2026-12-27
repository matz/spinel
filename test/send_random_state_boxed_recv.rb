# Random#state is private: a send reaches it on a value that may hold a
# Random or another object, a call with a receiver raises its NoMethodError.
c = Random.new(1)
d = Random.new(1)
p c.send(:state) == d.send(:state)
ARGV.each { c = Class.new }
x = [Random.new(1), 1][ARGV.size]
p x.send(:state).class
p x.__send__(:state) == Random.new(1).send(:state)
begin; x.state; rescue NoMethodError => e; puts e.message; end
y = [1, Random.new(1)][ARGV.size]
begin; y.send(:state); rescue NoMethodError => e; puts e.message; end
begin; x.public_send(:state); rescue NoMethodError => e; puts e.message; end
