require "delegate"
class User
  def initialize(n) = @n = n
  def name = @n
  def greet(g, &b) = b ? b.call("#{g}, #{@n}") : "#{g}, #{@n}"
end
u = SimpleDelegator.new(User.new("tom"))
p u.name
p u.greet("hi")
p u.greet("yo") { |s| s.upcase }
p u.respond_to?(:name), u.respond_to?(:nope)
p u.__getobj__.class
begin
  u.nope
rescue NoMethodError => e
  puts "NoMethodError"
end
u.__setobj__(User.new("ann"))
p u.name
p u == u.__getobj__
# a wrapper's hash is its target's, so eql? and hash agree
t = User.new("key")
w = SimpleDelegator.new(t)
p w.hash == t.hash, w.eql?(t)
