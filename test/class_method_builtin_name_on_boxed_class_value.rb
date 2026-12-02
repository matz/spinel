# A class method whose name is also a builtin method (count, first, take,
# sum, max, upcase, digits, sort, ...) is called on a Class value that sits
# in a boxed slot beside other kinds of values, not the builtin.

class User
  def self.count = 42
  def self.first = :alice
  def self.take(n) = [:alice, :bob].take(n)
  def self.sum(x) = 20 + x
  def self.max = 7
  def self.upcase = "U"
  def self.digits = [1]
  def self.sort = :sorted
  def self.to_a = :listed
end

module Registry
  def self.count = 5
  def self.first = 6
end

def model(name) = { "user" => User }[name]

p model("user")&.count
p model("user")&.first
p model("user")&.take(1)
p model("none")&.count

p [User, 1][0].count
p [User, 1][0].sum(2)
p [User, 1][0].max
p [User, 1][0].upcase
p [User, 1][0].digits
p (ARGV.empty? ? User : "s").count
p Object.const_get("User").first

k = User
k = 7 if ARGV.size > 5
p k.count

p [Registry, 1][0].count
p [Registry, 1][0].first

# the other values still take the builtin
def pick(i) = [User, [3, 1, 2], "ab", 15][i]
p pick(0).sort
p pick(1).sort
p pick(0).to_a
p pick(1).to_a
p pick(0).first
p pick(1).first
p pick(1).max
p pick(1).count
p pick(2).upcase
p pick(3).digits
