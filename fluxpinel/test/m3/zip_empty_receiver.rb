# Array#zip with no element does not ask an operand for each; Enumerable#zip
# asks it with no element too. Both ask it where there is an element.
class List
  include Enumerable
  def initialize(v) = @v = v
  def each(&b) = (@v.each(&b); self)
end
class Pair
  def to_ary = (puts "to_ary"; [7, 8])
end
def t(name)
  print name, ": "
  p yield
rescue TypeError => e
  puts "#{e.class}: #{e.message}"
end
[nil, 5, "s", :s, [], [1], 1.., [3].each, { a: 1 }].each do |a|
  t("array") { [].zip(a) }
  t("array, second") { [].zip([1], a) }
  t("array, block") { [].zip(a) { |r| p r } }
  t("enumerator") { [].each.zip(a) }
  t("hash") { {}.zip(a) }
  t("range") { (1...1).zip(a) }
  t("list") { List.new([]).zip(a) }
  t("one element") { [0].zip(a) }
end
t("to_ary") { [].zip(Pair.new) }
t("to_ary, one element") { [0].zip(Pair.new) }

# an Object Range with no member asks as Enumerable#zip does
class Step
  include Comparable
  attr_reader :n
  def initialize(n) = @n = n
  def <=>(other) = n <=> other.n
  def succ = Step.new(n + 1)
end
[nil, 1, [1]].each do |operand|
  p((Step.new(2)...Step.new(2)).zip(operand))
rescue TypeError => e
  puts e.message
end

# with no member, each operand is converted once
class Once
  def initialize = @asked = 0
  def to_ary
    @asked += 1
    puts "to_ary #{@asked}"
    []
  end
end
class Walked
  include Enumerable
  def each = yield(1)
end
NoMembers = Struct.new
[{}, 1...1, [].each, NoMembers.new].each do |receiver|
  p receiver.zip(Once.new)
  p receiver.zip(Once.new) { |row| p row } unless receiver.is_a?(Struct)
  p receiver.zip(Walked.new)
end

# a to_ary that gives nil is not asked again; each is asked for, and not called
class NilOnce
  def initialize = @asked = 0
  def to_ary
    @asked += 1
    puts "to_ary #{@asked}"
    @asked == 1 ? nil : []
  end
end
class NilOnceEach < NilOnce
  def each = raise("each is not called")
end
class Operand
  def self.each = raise("each is not called")
end
class HiddenEach
  private def each = 1
end
class Claims
  def respond_to?(name, all = false) = name == :each || super
end
class Denies
  def each = 1
  def respond_to?(name, all = false) = name != :each && super
end
string = +"s"
def string.each = raise("each is not called")
[{}, 1...1, [].each, List.new([]), NoMembers.new].each do |receiver|
  [NilOnce, NilOnceEach, HiddenEach, Claims, Denies].each do |k|
    t(k) { receiver.zip(k.new) }
    t(k) { receiver.zip(k.new) { |row| p row } } unless receiver.is_a?(Struct)
  end
  t("class") { receiver.zip(Operand) }
  t("class without each") { receiver.zip(List) }
  t("string") { receiver.zip(string) }
end

# a respond_to? of the operand is asked with the name alone
class Asked
  def initialize(answer) = @answer = answer
  def respond_to?(*args)
    return super if args[0] != :each
    p args
    @answer
  end
end
class AsksAll
  def respond_to?(name, all = false) = name == :each ? all : super
end
class AsksPublic
  def respond_to?(name, all = false) = name == :each ? !all : super
end
class TakesTwo
  def respond_to?(name, all) = name != :to_ary
end
class TakesOne
  def respond_to?(name) = name == :each
end
[{}, 1...1, [].each, List.new([]), NoMembers.new].each do |receiver|
  [Asked.new(true), Asked.new(nil), AsksAll.new, AsksPublic.new, TakesTwo.new, TakesOne.new].each do |operand|
    t(operand.class) { receiver.zip(operand) }
  rescue ArgumentError => e
    puts e.message
  end
end
