# A receiverless call in the block of instance_eval / instance_exec whose
# receiver is a class or a module reaches that class's or module's own
# class method, as self there is the receiver.
module Config
  @values = {}
  def self.values = @values
  def self.time_zone(name)
    @values[:time_zone] = name
  end
  def self.locale(name)
    @values[:locale] = name
  end
end

Config.instance_eval do
  time_zone "Asia/Tokyo"
end
Config.instance_exec("ja") { |l| locale l }
puts "time_zone: #{Config.values[:time_zone].inspect}"
puts "locale: #{Config.values[:locale].inspect}"

class Base
  def self.inherited_tag = "base"
end

class Widget < Base
  @count = 3
  class << self
    attr_accessor :count
    def label(x) = "widget #{x}"
    private def secret = "secret"
  end
  def self.make(n) = "made #{n}"
end

module Outer
  class Inner
    def self.tag(x) = "inner #{x}"
  end
end

puts Widget.instance_eval { make 1 }
p Widget.instance_eval { [self, name, inherited_tag, label(2), secret, count] }
p Widget.instance_eval { @count }
puts Widget.instance_exec(5, 6) { |a, b| make(a + b) }
x = 10
Widget.instance_eval { self.count = x }
p Widget.count
p Widget.instance_eval { new }.class
p Widget.instance_eval { respond_to?(:make) }
puts Outer::Inner.instance_eval { tag 1 }

v = Widget.instance_exec(4) do |n|
  next make(n) if n > 3
  "small"
end
puts v
r = [1, 2].map do |i|
  Widget.instance_eval do
    break :broke if i == 2
    make(i)
  end
end
p r

# a name the class does not answer raises when the block runs
begin
  Widget.instance_eval { self.missing_one }
rescue NoMethodError => e
  puts e.class
end

module Helpers
  extend self
  def shout(s) = s.upcase
end
puts Helpers.instance_eval { shout "hi" }
