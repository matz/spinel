# respond_to? on Dir answers for its class methods and takes a Symbol
# that is no path method

p Dir.respond_to?(:scan), Dir.respond_to?(:nope)
p Dir.respond_to?(:glob), Dir.respond_to?(:pwd), Dir.respond_to?(:children)
p Dir.respond_to?(:mkdir), Dir.respond_to?(:fchdir), Dir.respond_to?(:each_child)
p Dir.respond_to?("glob"), Dir.respond_to?(:foreach, false)
p Dir.respond_to?(:new), Dir.respond_to?(:open)
