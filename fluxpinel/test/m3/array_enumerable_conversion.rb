class Items
  include Enumerable

  def each
    yield :first
    yield :second, :third
  end
end

class ExplicitItems < Items
  def to_a = [:explicit]
end

class ArrayItems < Items
  def to_ary = [:implicit]
end

class HiddenItems < Items
  undef_method :to_a
end

class DeniedItems < Items
  def respond_to?(method, include_private = false)
    method == :to_a ? false : super
  end
end

p Array(Items.new)
p Array(ExplicitItems.new)
p Array(ArrayItems.new)
[HiddenItems, DeniedItems].each do |klass|
  items = klass.new
  p Array(items).first.equal?(items)
end

# respond_to? gets the name and true, as CRuby passes them
class TwoArguments < Items
  def respond_to?(method, include_private) = false
end

class DeniedPrivate < Items
  def respond_to?(method, include_private = false) = include_private ? false : super
end

class OneArgument < Items
  def respond_to?(method) = method == :to_a
end

[TwoArguments, DeniedPrivate].each do |klass|
  items = klass.new
  p Array(items).first.equal?(items)
end
p Array(OneArgument.new)

class BasicItems < BasicObject
  include ::Enumerable

  def each = yield(:basic)
end

class TextItems < String
  include Enumerable

  def each = yield(:text)
end

class ClassItems
  extend Enumerable

  def self.each = yield(:class)
end

module ModuleItems
  extend Enumerable

  def self.each = yield(:module)
end

p Array(BasicItems.new)
p Array(TextItems.new("text"))
p Array(ClassItems)
p Array(ModuleItems)

# zip reads as many elements as the receiver has
class Endless
  include Enumerable

  attr_reader :count

  def each
    @count = 0
    loop { yield @count += 1 }
  end
end

class DeniedEach < Items
  def respond_to?(method, include_private = false) = method == :each ? false : super
end

class NoEach
  include Enumerable
end

class OnlyEach
  def each
    yield 1
    yield 2, 3
  end
end

endless = Endless.new
p [7, 8].zip(endless)
p endless.count
p (1..2).zip(endless)
p Items.new.zip(endless)
p [7, 8].zip(ExplicitItems.new, OnlyEach.new)
p [7, 8].zip(ClassItems)
p [].zip(endless)
rows = []
p [7, 8].zip(endless) { |row| rows << row }
p rows
[DeniedEach, NoEach].each do |klass|
  [7].zip(klass.new)
rescue TypeError => error
  puts error.message
end
