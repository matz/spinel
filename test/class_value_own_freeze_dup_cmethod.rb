# A class value held beside other values answers its own class method of a
# copy or freeze name, though another class has an instance method of it.
class User
  def self.freeze = :user_freeze
  def self.dup = :user_dup
  def self.clone = :user_clone
  def self.itself = :user_itself
end
class Gone
  def self.freeze
  end
end
def pick(i) = [User, [1, 2], "ff", 3, Gone][i]
p pick(0).freeze, pick(0).dup, pick(0).clone, pick(0).itself
p pick(4).freeze
p pick(1).freeze, pick(2).dup, pick(3).itself
class Other
  def freeze = :other
  def dup = :other
  def clone = :other
  def itself = :other
end
