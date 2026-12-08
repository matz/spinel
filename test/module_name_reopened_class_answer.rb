# A program's own Module#name answers for a Class object, though the
# compiler takes the core one to answer a String: what it gives back here is
# a class, and the class method called on it runs, whether the value is used
# at once, kept in a Hash or a local, or handed back by a method.
class Helper
  def self.build = "built"
end

class Entry
  def build = "entry"
end

class Module
  def name = Helper
end

class Foo; end
class Bar; end

k = [Foo, Bar][ARGV.size]
p Entry.new.build
p k.name.build
map = {}
map[:x] = k.name
p map[:x].build
x = k.name
p x.build
def via(c) = c.name
p via(k).build
