# a splat into a class method of a builtin which the program reopens spreads as
# it does where the builtin is left alone
class File
  def self.zz = "zz"
end
class Time
  def zz = 1
end
module Math
  def self.zz = 1
end
class Dir
  def self.basename(a) = a * 2
end
path = "splat_reopen.txt"
File.write(path, "hello")
a = [3]
p File.read(path, *a), File.zz
p Time.now(*[]).class
p File.exist?(*[path]), File.size(*[path]), File.join(*%w[a b]), File.extname(*["x.rb"])
p Math.sqrt(*[4.0]), Math.zz
p Dir.exist?(*["."]), Dir.basename(*["q"])
File.delete(path)
