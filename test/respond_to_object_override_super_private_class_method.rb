# Object#respond_to? calls super. A class value's respond_to?(name, true) returns
# true for a private or protected class method, and respond_to?(name) returns false.
class Object
  def respond_to?(n, a = false)
    super
  end
end
class Foo
  def self.sec; 1; end
  def self.pub; 2; end
  private_class_method :sec
  class << self
    protected def prot; 3; end
  end
end
class Bar < Foo
  def self.own; 4; end
  private_class_method :own
end
module Mod
  def self.msec; 5; end
  private_class_method :msec
end
names = [:sec, :pub, :prot, :own, :msec, :nope, :new]
[Foo, Bar, Mod].each do |k|
  names.each do |n|
    puts "#{k} #{n} #{k.respond_to?(n)} #{k.respond_to?(n, true)} #{k.respond_to?(n, false)}"
  end
end
n = ARGV.empty? ? :sec : :pub
flag = ARGV.empty?
puts Foo.respond_to?(n)
puts Foo.respond_to?(n, true)
puts Foo.respond_to?(n, flag)
puts Foo.respond_to?(n, !flag)
puts Bar.respond_to?(n, true)
