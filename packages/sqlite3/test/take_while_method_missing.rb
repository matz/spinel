# spinel: not-cruby -- the reference Ruby may have no sqlite3 gem
require "sqlite3"

# take_while with two block parameters, in a block that instance_exec runs later
# on an object with a method_missing, beside a C extension: the step the compiler
# takes the element with is no call for the method_missing.
class Example
  def method_missing(name, *args)
    puts "missing #{name} #{args.size}"
    args.size
  end

  def respond_to_missing?(_name, _all = false) = true
end

class Rows
  def initialize(db) = @db = db

  def each(&block)
    @db.each_row(nil, &block)
  end
end

class Source
  def each_row(_sql)
    yield [1, 2]
  end
end

BLOCKS = []

def it(&block)
  BLOCKS << block
end

it { p [1, 2].zip([1, 3]).take_while { |one, other| one == other } }
it { p [[1, 1], [2, 3], [4, 4]].drop_while { |one, other| one == other } }
it { p unknown(1) }
BLOCKS.each { |block| Example.new.instance_exec(&block) }
Rows.new(Source.new).each { |row| p row }
