# A send of a writer's name to an object whose method_missing takes it hands
# the method_missing its block, beside a class with the attribute.
class Recv
  def method_missing(name, *args, &blk) = [name, args, blk&.call]
  def respond_to_missing?(n, p = false) = true
end
class Row
  attr_accessor :size
end
t = [Recv.new, Row.new][ARGV.size]
name = :size=
p t.public_send(name, 1) { 2 }
n = ARGV.empty? ? :size= : :other
p t.public_send(n, 3) { 4 }
p Recv.new.public_send(n, 5) { 6 }
