# A class method a builder's block defines, where the builder stands under
# a condition in a value, answers a call of it later in the same statement.
class S
  def self.z = :s
end
x = (ARGV.empty? ? Struct.new(:a) { def self.z = :y } : S).z
p x
p((Struct.new(:a) { def self.w = :w } if ARGV.empty?).w)
y = (ARGV.size > 9 ? Data.define(:b) { def self.z = :d } : S).z
p y
