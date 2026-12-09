# A method a Module reopening defines, which every class and module answers,
# and a singleton method of Class of the same name, which Class itself
# answers ahead of it: a class value only the run knows reaches each, a
# class made at run time too, and a name only Class's singleton defines
# raises NoMethodError on any other class.
class Module
  def hello = :m
end
class Class
  def self.hello = :c
  def self.bye = :b
end
k = [Class, Module, Integer][ARGV.size]
p k.hello
m = [Module, Class][ARGV.size]
p m.hello
c = [Comparable, Class][ARGV.size]
p c.hello
anon = Class.new
a = [anon, Class][ARGV.size]
p a.hello
i = [Integer, Class][ARGV.size]
p i.hello
begin
  p i.bye
rescue NoMethodError => e
  puts e.message
end
