# A send by a name the run gives to a local that holds a class or nil runs
# Class's allocate and new on the class, and raises NoMethodError on nil.
class K
  def v = @v
  def initialize = @v = 1
end
k = K
k << { "k" => 1 } if false
k = nil if ARGV.size > 99
p [:allocate, :new].map { |m| k.send(m).v }
m = [:allocate, :name][ARGV.size]
p k.__send__(m).class
j = [nil, K][ARGV.size]
begin
  j.send([:allocate][ARGV.size])
rescue NoMethodError => e
  p e.message
end
