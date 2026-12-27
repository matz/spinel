# A top-level def called in a block instance_exec runs, where another class
# hides a method of its name: the def is Object's, and its value is the call's.
class Row
  attr_reader :state

  def initialize = @state = 3

  private

  def ids(text) = [text]

  protected

  def names(text) = [text]
end

# Runs a block it is handed at once.
class Example
  def run(&) = instance_exec(&)
end

class Named
  def run(&block) = instance_exec(&block)
end

# Keeps the block and runs it later.
class Kept
  def initialize(&block) = @block = block
  def run = instance_exec(&@block)
end

# Has a method of the name itself, which comes first.
class Own
  def run(&) = instance_exec(&)

  private

  def ids(text) = "own #{text}"
end

def ids(list) = list.map { |item| item + 1 }
def names(list) = list.map(&:to_s)
def state = "top"
def each_id(list) = list.map { |item| yield item }

p Row.new.state
p(Example.new.run { ids([4]) })
p(Example.new.run { names([4]) })
p(Example.new.run { state })
p(Example.new.run { [ids([4]), state] })
p(Example.new.run { each_id([4]) { |id| id * 2 } })
p(Named.new.run { ids([5]) })
value = Named.new.run { ids([6]) }
p value.sum
p(Kept.new { ids([7]) }.run)
p(Kept.new { names([7]) }.run)
p(Kept.new { state }.run)
p(Own.new.run { ids([8]) })

# A def of Object written as such.
class Object
  def twice(value) = value * 2
end

p(Example.new.run { twice(4) })
p(Example.new.run { twice("ab") })

# A def in the block of a top-level call, as a spec's `describe` holds its helpers.
EXAMPLES = []
def describe(_name, &block) = block.call
def it(&block) = EXAMPLES << Kept.new(&block)

class Table
  def totals = [rows(2), label]

  private

  def rows(count) = count
  def label = "table"
end

describe "a table" do
  def rows(count) = Array.new(count) { |index| index }
  def label = "helper"

  it { rows(3) }
  it { [1, 2].map { |count| rows(count) } }
  it { label }

  describe "within another" do
    it { rows(1) }
  end
end

p Table.new.totals
EXAMPLES.each { |example| p example.run }
