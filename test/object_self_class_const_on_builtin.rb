# `self.class::NAME` in a method of Object on a builtin's value raises the path's NameError, and defined? gives nil
class Object
  def look = self.class::String
  def look2 = self.class::Zed
  def has = defined?(self.class::Zed)
end
[-> { "s".look }, -> { [1].look2 }, -> { 1.look2 }, -> { :s.look2 }, -> { 1.5.look2 }, -> { nil.look2 }, -> { {}.look2 }, -> { (1..2).look2 }, -> { true.look2 }].each do |f|
  f.call
rescue NameError => e
  p e.class, e.message, e.name, e.receiver
end
p "s".has, 1.has, [].has

# a name CRuby holds under some builtin is not answered nil (a stop, which the rescue reads as CRuby does)
class Object
  def max = defined?(self.class::MAX)
  def buffer = defined?(self.class::Buffer)
  def seek_hole = defined?(self.class::SEEK_HOLE)
end
p((1.5.max rescue "constant"))
p(($stdout.buffer rescue "constant"), ($stdout.seek_hole rescue "constant"))
