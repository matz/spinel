# An inherited class method that calls an overridden class method on self
# runs each class's override, whether its copy for the class is folded into
# the original or kept apart.

class Record
  def self.table; "records"; end
  def self.prefix; "r"; end
  def self.find(id)
    "#{prefix}:#{table}:#{id}"
  end
  def self.count(n)
    total = 0
    i = 0
    while i < n
      total += table.size
      i += 1
    end
    total
  end
end

# overrides one
class User < Record
  def self.table; "users"; end
end

# below User with no override of its own: User's
class Admin < User
end

# overrides both
class Post < Record
  def self.table; "posts"; end
  def self.prefix; "p"; end
end

# overrides only what an intermediate class does
class Mid < Record
  def self.prefix; "m"; end
end
class Leaf < Mid
end

# no override
class Plain < Record
end

[Record, User, Admin, Post, Mid, Leaf, Plain].each do |k|
  puts k.find(7)
end
puts Record.find(1)
puts User.find(2)
puts Admin.find(3)
puts Post.find(4)
puts Mid.find(5)
puts Leaf.find(6)
puts Plain.find(8)
puts Record.count(2)
puts User.count(3)
puts Admin.count(1)
puts Post.count(2)

# an override answering another type: its class keeps a copy of its own
class Counter
  def self.step; 1; end
  def self.run(n)
    s = step
    "#{s} #{n}"
  end
end
class FloatCounter < Counter
  def self.step; 0.5; end
end
class BigCounter < Counter
  def self.step; 10; end
end
puts Counter.run(1)
puts FloatCounter.run(2)
puts BigCounter.run(3)
