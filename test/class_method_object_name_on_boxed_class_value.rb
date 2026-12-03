# A class method named like a builtin that reads its receiver first (zip,
# product, combination, tally, hex, oct), or like one every class and module
# answers (to_s, inspect, freeze), is called on a Class value held in a boxed
# slot. A class or module without such a method keeps the builtin's answer,
# and the other values take the builtin.

class User
  def self.zip(x) = [:zipped, x]
  def self.product(x) = :product
  def self.combination(n) = "#{n} at a time"
  def self.tally = { a: 1 }
  def self.hex = 255
  def self.oct = 8
  def self.to_s = "UserClass"
  def self.inspect = "#<UserClass>"
  def self.freeze
    puts "freezing User"
    self
  end
end

class Plain; end

module Tools
  def self.to_s = "ToolsModule"
end

def pick(i) = [User, [1, 2], "ff", Plain, Tools, 3][i]

p pick(0).zip(1)
p pick(0).product(1)
p pick(0).combination(2)
p pick(0).tally
p pick(0).hex
p pick(0).oct
p pick(0).to_s
p pick(0).inspect
p pick(0).freeze

p pick(1).zip([3, 4])
p pick(1).product([5])
p pick(1).combination(2).to_a
p pick(1).tally
p pick(2).hex
p pick(2).oct

p pick(3).to_s
p pick(3).inspect
p pick(3).freeze
p pick(4).to_s
p pick(4).inspect
p pick(5).to_s
p pick(5).inspect
p pick(2).to_s
p pick(2).inspect
puts "#{pick(0)} #{pick(3)} #{pick(4)}"
