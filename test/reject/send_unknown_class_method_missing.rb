# a send by a run-time name to a class known only at run time, whose own method_missing may answer: not reached, so refused
class Conf
  def self.method_missing(n, *a) = n == :zork ? [:missing, n, a] : super
  def self.respond_to_missing?(n, all = false) = n == :zork || super
  def self.real = "real"
  def settings = self.class
end
def nm(s) = (ARGV[0] || s).to_sym
s = Conf.new.settings
p s.send(nm("real")), s.send(nm("zork"), 1)
begin
  s.send(nm("nope"))
rescue NoMethodError => e
  puts e.message
end
