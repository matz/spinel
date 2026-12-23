# A to_s or inspect that takes parameters and that a prepend or a def under
# a condition puts behind a run-time choice is called with no argument by
# interpolation, puts, print and p.
class A
  def to_s(*args) = "A#{args}"
end
module M
  def to_s(format = "F") = super(format)
end
A.prepend(M)
puts A.new.to_s, "#{A.new}"
puts A.new
print A.new, "\n"

class B
end
module Named
  def to_s(name = "B") = name
  def inspect(depth = 1) = "I#{depth}"
end
B.prepend(Named)
puts "#{B.new}"
p B.new

class C
  def to_s = "own"
end
module Keyed
  def to_s(k: 8) = "#{k} #{super()}"
end
C.prepend(Keyed)
puts "<#{C.new}>"
puts C.new

class D
  def inspect = "D"
end
module Blocked
  def inspect(&block) = "#{block ? 'block' : 'none'} #{super()}"
end
D.prepend(Blocked)
p D.new

class E
  if ARGV.empty?
    def to_s(a = 2) = "E#{a}"
  end
end
puts "#{E.new}", E.new

class F
end
class G < F
end
module Splat
  def to_s(*args) = "F#{args.size}"
end
F.prepend(Splat)
[F.new, G.new].each { |o| puts "#{o}" }

class H
end
module Needy
  def to_s(a) = "H#{a}"
end
H.prepend(Needy)
begin
  puts "#{H.new}"
rescue ArgumentError => e
  puts e.message
end
puts H.new.to_s(3)
