# An attr writer called for its value on a boxed receiver, where a class
# method of the name exists (the receiver may be that Class, or not).
def id(v) = v
id("x")
class Config
  attr_accessor :count
end
class Admin
  def self.config = @config ||= id(Config.new)
  def self.count=(v); config.count = v; end
end
Admin.count = 1
p Admin.config.count

class Panel
  def self.count=(v); @c = v * 2; end
  def self.c = @c
end
c = id(Config.new)
def setit(o, v) = (o.count = v)
p setit(c, 3), c.count
p setit(Panel, 5), Panel.c
p((setit("s", 1) rescue $!.class))
