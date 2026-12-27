# `extend Kernel` changes nothing on a class, a module or main: each is an
# Object, whose singleton already has Kernel. A def that comes later in the
# body is still not there at a call that runs before it.
class P
  extend Kernel unless ARGV.size < 100
  def a = 1
end
class Q < P
  def self.go = (new.a rescue "nm")
  puts go
  def a = 10
  puts go
end

class Q2
  extend Kernel
  def self.go = new.b
  def b = 1
  p go
  def b = 2
  p go
end

module M
  extend Kernel
  def self.h = :h1
  p h
  def self.h = :h2
  p h
end

p(true.respond_to?(:t_late) ? true.t_late : :guarded)
class TrueClass
  extend Kernel unless ARGV.size < 100
  def t_late = 4
end
p true.t_late

class Peer
end
def show(value)
  p [value.size, value <=> "z"]
end
text = +"abc"
show([text, Peer.new][0])
class String
  begin; rescue StandardError; extend Kernel; end
  def <=>(other) = 42
end
show([text, Peer.new][0])

extend Kernel
def t = 1
p t
def t = 2
p t
