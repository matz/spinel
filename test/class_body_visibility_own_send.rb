# A class method send of the class's own takes `send(:private)`: no visibility word runs.
def try(o, m) = (o.public_send(m) rescue "#{$!.class}: #{$!.message}")
class OwnSend
  def self.send(*a) = puts("own send #{a.inspect}")
  send(:private)
  def a = 1
end
puts OwnSend.new.a
class SubSend < OwnSend
  send(:private)
  def b = 2
end
puts SubSend.new.b
class OwnWord
  def self.private(*a) = puts("own private #{a.inspect}")
  private if ARGV.empty?
  def a = 1
end
puts try(OwnWord.new, :a)
