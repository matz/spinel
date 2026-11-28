class Base
  def self.make = new(tag: 7)
  def initialize(extra = fallback, tag:) = (@tag = tag)
  def fallback = 1
end
class Child < Base
  def self.make = super
  def initialize(tag:) = (@tag = tag)
end
begin
  puts Child.make.class
rescue ArgumentError => error
  puts "#{error.class}: #{error.message}"
end

class NoKwBase
  def self.make(kw) = new(1, **kw)
  def initialize(x, **kw) = (@x = x)
end
class NoKwChild < NoKwBase
  def self.make(kw) = super
  def initialize(**nil) = (@x = 0)
end
full = { a: 1 }
empty = { a: 1 }
empty.clear
puts NoKwBase.make(full).class
[true, false].each do |use_full|
  kw = use_full ? full : empty
  begin
    puts NoKwChild.make(kw).class
  rescue ArgumentError => error
    puts "#{error.class}: #{error.message}"
  end
end
