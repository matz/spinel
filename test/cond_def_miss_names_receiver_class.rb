# A call to a def under a condition, before any of its arms has run,
# raises NoMethodError naming the receiver's own class: an Integer or a
# Float for a reopened Numeric's, a subclass's object for a class's.
begin; p(2.num_pub); rescue NoMethodError => e; puts e.message; end
begin; p(2.5.num_pub); rescue NoMethodError => e; puts e.message; end
class Numeric
  def num_pub = :num_pub if ARGV.empty?
end
p 2.num_pub

class A
  def m = 1 if ARGV.size > 99
  def self.k = 2 if ARGV.size > 99
end
class B < A; end
[A.new, B.new].each do |o|
  begin
    o.m
  rescue NoMethodError => e
    puts e.message
    p e.receiver.class
  end
end
begin
  A.k
rescue NoMethodError => e
  puts e.message
end

class Array
  def pick = 1 if ARGV.size > 99
end
begin
  [1].pick
rescue NoMethodError => e
  puts e.message
end
