# A reopened Array, Hash or String that hooks freeze without super, and dup,
# clone and frozen? with super.
class Array
  def freeze
    puts "Array#freeze"
    self
  end

  def dup = (puts "Array#dup"; super)
  def clone = (puts "Array#clone"; super)
  def frozen? = (puts "Array#frozen?"; super)
end

class Hash
  def freeze
    puts "Hash#freeze"
    self
  end

  def dup = (puts "Hash#dup"; super)
  def clone = (puts "Hash#clone"; super)
  def frozen? = (puts "Hash#frozen?"; super)
end

class String
  def freeze
    puts "String#freeze"
    self
  end

  def dup = (puts "String#dup"; super)
  def clone = (puts "String#clone"; super)
  def frozen? = (puts "String#frozen?"; super)
end

a = [1, 2].freeze
p a, a.dup, a.clone, a.frozen?
h = { a: 1 }.freeze
p h, h.dup, h.clone, h.frozen?
s = "xy".dup.freeze
p s, s.dup, s.clone, s.frozen?
