# A delegated `select` beside a class method of the name, whose one parameter an
# Array's `select` does not take.
require "delegate"
class TL < SimpleDelegator
end
class Q
 def self.all = [1, 2]
 def self.select(n) = all.select { |s| s == n }
end
p Q.select(1)
t = ARGV.size > 5 ? nil : TL.new([3, 4, 5])
puts t.size
p t.select { |x| x > 3 }
