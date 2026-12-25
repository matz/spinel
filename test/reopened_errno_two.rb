# two Errno classes reopened, each in two bodies, keep the class side of each
class Errno::EACCES
  def self.y = 2
end
class Errno::EPERM
  def self.x = 1
end
class Errno::EACCES
  def self.who = self.name
  def self.make = allocate
  def self.miss = self.x
end
class Gone < Errno::EPERM
end
p Errno::EACCES.y
p Errno::EPERM.x
p Errno::EACCES.who
p Errno::EACCES.make.class
p Errno::EACCES.allocate.class
begin
  p Errno::EACCES.miss
rescue NoMethodError => e
  puts e.message
end
begin
  p Errno::EACCES.send(:x)
rescue NoMethodError => e
  puts e.message
end
K = Errno::EPERM
p K.superclass
p K.ancestors.include?(StandardError)
p Errno::EPERM.x
p [Errno::EPERM, Errno::EACCES][ARGV.size].allocate.class
p Gone.new("g").message

# a header with the superclass the class has is the same reopening
class Math::DomainError < StandardError
  def hb = 3
end
p Math::DomainError.new("x").hb, Math::DomainError.new("x").message
begin
  Math.sqrt(-1)
rescue Math::DomainError => e
  p e.hb, e.class
end
Sys = SystemCallError
class Errno::ENOENT < ::SystemCallError
  def hb = 4
end
class Errno::ENOENT < Sys
  def hc = hb + 1
end
class Errno::EPIPE < (SystemCallError)
  def hb = 6
end
begin
  File.open("/no/such")
rescue Errno::ENOENT => e
  p e.hc, e.class, e.class.superclass
end
p Errno::ENOENT.new("x").hb, Errno::EPIPE.new.hb, Errno::EPIPE.new.message
