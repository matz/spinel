# `self.class.new` in a String method builds the program's subclass for one of its instances
class String
  def self.m = "S"
  def u = self.class.new.class.m
  def nw = self.class.new
  def build
    s = self.class.new
    s << self << "!"
    s
  end
end
class A < String
  def self.m = "A"
  def initialize(x = "d") = super(x)
end
p A.new("a").u, "b".u
p A.new("y").nw, "x".nw
p A.new("y").nw.class, "x".nw.class, A.new("y").nw.empty?
p "x".build, A.new("y").build, A.new("y").build.class, "x".build.class
