# An attr_* in an iterator's block of a class body replaces a def of the
# name only where the block ran: `ARGV.each { attr_reader :v }` with no
# argument leaves `def v` the method.
class Box
  def v = 99
  ARGV.each { attr_reader :v }
  def u = 97
  ARGV.each { attr_accessor :u }
  def s = 95
  [].each { attr_reader :s }
  def t = 94
  [1].each { attr_reader :t }
end
b = Box.new
p b.v, b.u, b.s, b.t
p b.respond_to?(:u=)
