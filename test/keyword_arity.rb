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
