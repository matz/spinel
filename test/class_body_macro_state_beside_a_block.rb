# A class body whose block writes, or whose statement reads, one of the
# class's instance variables: a macro still builds its names from the value
# another one was given, before that statement or after it.
module Registry
  def self.on(&blk) = @hook = blk
  def self.fire = @hook.call(1)
end

module Macros
  def attribute(name)
    define_method("#{name}_#{sfx}") { name.to_s }
  end
end

class ABlock
  extend Macros
  @sfx = "a"
  def self.sfx = @sfx
  [1, 2].each { |n| @seen = n }
  attribute :title
  @sfx = "b"
  attribute :body
  p @seen
end
p ABlock.instance_methods(false).sort

class AKeptBlock
  extend Macros
  Registry.on { |n| @seen = n }
  @sfx = "a"
  def self.sfx = @sfx
  Registry.fire
  attribute :title
  p @seen
end
p AKeptBlock.instance_methods(false).sort

class ARead
  extend Macros
  @sfx = "a"
  def self.sfx = @sfx
  p @sfx
  puts "suffix #{@sfx}"
  attribute :title
end
p ARead.instance_methods(false).sort

class ByName
  extend Macros
  ByName.instance_variable_set(:@sfx, "a")
  def self.sfx = @sfx
  attribute :title
  ByName.instance_variable_set(:@sfx, "b")
  attribute :body
end
p ByName.instance_methods(false).sort

class AnArray
  extend Macros
  @list = [:id]
  def self.sfx = @list.size
  def self.noop; end
  noop
  puts @list.size
  attribute :title
end
p AnArray.instance_methods(false).sort

class ANestedClass
  extend Macros
  @sfx = "a"
  def self.sfx = @sfx
  class Inner
    [1].each { @sfx = "c" }
    p @sfx
  end
  define_method(:write) { @sfx = "d" }
  attribute :title
end
p ANestedClass.instance_methods(false).sort

class AReader
  extend Macros
  @list = [:id, :name]
  def self.sfx = @list.size
  def self.list = @list
  list.each { |n| puts n }
  NAMES = list.map(&:to_s)
  attribute :title
end
p AReader.instance_methods(false).sort
