# Compiled code that calls a method on an object of a script's class under
# String, Array, Hash or Time. A call there runs the builtin method, so it is
# an error where the script's class has a method of the name (docs/design.md,
# section 5.1). CRuby calls the script's, so the answer is in the .expected
# file; each line but the NotImplementedError ones is that of CRuby.

def tried(label, value)
  FxKernel.calls.each do |name|
    v = value.call
    answer = begin
      FxKernel.call_of(name, v).inspect
    rescue NoMethodError
      next
    rescue NotImplementedError, StandardError => e
      "#{e.class}: #{e.message}"
    end
    puts "#{label} #{name} #{answer}"
  end
end

class PlainText < String; def shout = "#{upcase}!"; end
class PlainList < Array; def second = self[1]; end
class PlainTable < Hash; def second = values[1]; end
tried("PlainText", -> { PlainText.new("ab") })
tried("PlainList", -> { PlainList.new([3, 4]) })
tried("PlainTable", -> { PlainTable.new.merge!(0 => 1) })

class Text < String
  def upcase = "TEXT"
  def size = 100
  def empty? = true
  def +(other) = "plus"
  def to_s = "text"
  def ==(other) = true
end

class List < Array
  def size = 100
  def [](i) = 100
  def map = [100]
  def detect = 100
  def each = self
  def each_with_index = [100].each
  def sort_by = [100]
  def each_slice(n) = self
  def +(other) = [100]
  def <<(item) = self
  def inspect = "list"
  def nil? = true
end

class Table < Hash
  def []=(key, value)
    super(key, 100)
  end
  def size = super + 100
  def map = [100]
  def respond_to?(name, all = false) = name == :upcase
end

class Moment < Time
  def year = 100
end
tried("Text", -> { Text.new("ab") })
tried("List", -> { List.new([3, 4]) })
tried("Table", -> { Table.new.merge!(0 => 1) })
tried("Moment", -> { Moment.at(0, in: "+09:00") })

# below a compiled class, from a module, and a method taken away
class Under < FxKernel::Rows; def size = 100; end
module Sized; def size = 100; end
class With < Array; include Sized; end
class Before < Array; prepend Sized; end
class Without < Array; undef size; end
class Below < Text; end
{ Under: Under.new, With: With.new([1]), Before: Before.new([1]), Without: Without.new([1]), Below: Below.new("ab") }.each do |label, v|
  answer = begin
    FxKernel.call_of(:size, v).inspect
  rescue NotImplementedError, NoMethodError => e
    "#{e.class}: #{e.message}"
  end
  puts "#{label} #{answer}"
end
