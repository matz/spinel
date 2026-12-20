# An include of a program module in a reopening of a builtin class, under
# a run-time condition, gives the class the module's methods once the
# include has run, and leaves the class without them where it did not.

module Flag
  def flag? = true
  def dbl = self + self
end

module Tag
  def tag(x) = "#{self}:#{x}"
end

module Never
  def never = :never
end

p 3.respond_to?(:flag?)

class Integer
  if ARGV.empty? then include Flag end
end

class String
  include Tag unless ARGV.size > 0
end

class Array
  include Never if ARGV.size > 5
end

class Numeric
  include Tag if ARGV.empty?
end

p 3.flag?
p 4.dbl
p 3.send(:flag?)
p [3, 4].map(&:dbl)
p "a".tag(1)
p 1.5.tag(2)
p 3.respond_to?(:flag?)
p "s".respond_to?(:tag)
p [1].respond_to?(:never)
p 5.is_a?(Flag)
p Integer.include?(Flag)
p Array.include?(Never)

def twice(x) = x.dbl
p twice(21)

x = ARGV.empty? ? 7 : "str"
p x.respond_to?(:dbl)
p x.dbl

begin
  [1].never
rescue NoMethodError => e
  puts e.message
end
