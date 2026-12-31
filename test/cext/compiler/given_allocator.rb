class Ledger
  attr_reader :name

  def initialize(name, *amounts)
    @name = name
    amounts.each { |a| add(a) }
  end

  def line = "#{@name}: #{total} (#{last.inspect})"
end
require_relative "given_allocator"

class Cashbook < Ledger
  def add(amount) = super(amount * 2)
end

book = Ledger.new("book", 3, 4)
p book.line, book.add(5).equal?(book), book.total, book.last, book.name
p Cashbook.new("cash", 10).line, Ledger.new("empty").line
begin
  Ledger.new("bad", "x")
rescue TypeError => e
  puts e.message
end
books = Array.new(200) { |i| Ledger.new("b#{i}", i, 1) }
p books.sum(&:total), books.last.line, books.first.last
p Ledger.instance_method(:add).owner, Cashbook.superclass, book.instance_variables
