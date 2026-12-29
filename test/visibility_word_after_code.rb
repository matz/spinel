# Code that runs between a def and the word that closes it meets the method as the def left it.

def called(o) = (o.m rescue "#{$!.class}: #{$!.message}")
$log = []

class Hooked
  def self.method_added(n) = ($log << called(new) if n == :m)
  def m = 1
  private :m
end
class Named
  def self.names = ($log << called(new); [:m])
  def m = 2
  private(*names)
end
class Built
  def initialize(o = nil) = ($log << called(o) if o)
  def m = 3
  ONE = new(new)
  private :m
end
class Split
  def m = 4
end
class Other
  $log << called(Split.new)
end
class Split
  private :m
end
class Quiet
  def m = 5
  LIMIT = 10
  private :m
end

p $log
p called(Hooked.new), called(Named.new), called(Built.new), called(Split.new), called(Quiet.new)
