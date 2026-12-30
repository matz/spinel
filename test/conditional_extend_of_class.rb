# C.extend(M) at the top level, where the statement may not run.
module Hi
  def hi = "hi from #{name}"
end
module Yo
  def self.extended(base)
    puts "#{base} gets Yo, has Hi: #{base.is_a?(Hi)}"
  end
  def yo = :yo
end
class A; end
class B; end
class Sub < B; end
module Mod; end

A.extend(Hi) if ARGV.empty?
B.extend(Hi) unless ARGV.empty?
p A.hi, A.is_a?(Hi), B.is_a?(Hi), B.respond_to?(:hi)
begin
  B.hi
rescue NoMethodError
  puts "B has no hi"
end

# several modules, the last first, in a begin
begin
  B.extend Hi, Yo
rescue => e
  p e
end
p B.hi, B.yo, Sub.hi, Sub.is_a?(Yo)

# a module as the receiver, in a case
case ARGV.size
when 0 then Mod.extend(Hi)
else Mod.extend(Yo)
end
p Mod.hi, Mod.is_a?(Yo)

# the value of the statement is the receiver
class C; end
x = if ARGV.empty?
  C.extend(Hi)
end
p x, x.hi

# a hook that raises: the statements behind it do not run
module Bad
  def self.extended(base) = raise("no #{base}")
end
class D; end
begin
  puts "before"
  D.extend Bad
  puts "not reached"
rescue => e
  puts e.message
else
  puts "not here"
ensure
  D.extend Hi
end
p D.hi

# where one ran twice
class E; end
2.times { |i| puts i }
if E.name == "E"
  E.extend Hi
  E.extend Hi if E.is_a?(Hi)
end
p E.hi, E.singleton_methods(false)
