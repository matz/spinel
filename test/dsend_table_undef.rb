# undef in a subclass, remove_method, a conditional define_method, a
# singleton method of one object, and class methods, through a send by a
# computed name.
class Base
  def hello = "base hello"
  def bye = "base bye"
  def self.make = "Base.make"
  def self.kind = "base kind"
end

class Sub < Base
  def hello = "sub hello"
  undef bye
  def self.kind = "sub kind"
end

class Sub2 < Base
  def hello = "sub2 hello"
  remove_method :hello
end

class Flex
  FLAG = ARGV.empty?
  define_method(:dyn) { "dyn defined" } if FLAG
  define_method(:never) { "never" } unless FLAG
end

objs = [Base.new, Sub.new, Sub2.new]
objs.each do |o|
  m = "hel" + "lo"
  puts "#{o.class}##{m}: #{o.send(m)}"
end
# (one receiver class per send of the undefined name)
by = "by" + "e"
puts Base.new.send(by)
begin
  puts Sub.new.send(by)
rescue NoMethodError => e
  puts e.message
end
puts Sub2.new.send(by)

f = Flex.new
%w[dyn never].each do |m|
  begin
    puts f.send(m.dup)
  rescue NoMethodError => e
    puts e.message
  end
end

s = Base.new
def s.solo = "solo #{hello}"
[s, Base.new].each do |o|
  begin
    puts o.send("so" + "lo")
  rescue NoMethodError => e
    puts e.message
  end
end

[Base, Sub, Sub2].each do |k|
  %w[make kind].each do |m|
    puts k.send(m.dup)
  end
  begin
    k.send("ma" + "ke2")
  rescue NoMethodError => e
    puts e.message
  end
end
