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

# a module function's instance side comes over only when the include runs
module ModFnCond
  module_function
  def mf_answer = 42
end
class Integer
  if ARGV.any?
    include ModFnCond
  end
end
begin
  p 3.send(:mf_answer)
rescue NoMethodError
  puts "NoMethodError"
end

# an ancestor's include reaches a value whose own class is reopened too
module AncCond
  def anc_answer = 1
end
class Numeric
  if ARGV.empty?
    include AncCond
  end
end
class Integer
  def own_answer = 2
end
p 3.respond_to?(:anc_answer)
p 3.anc_answer
p 3.5.respond_to?(:anc_answer)
