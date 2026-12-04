# The streaming helpers of select and map serve a receiver typed as a class
# with #each only while it stays so: a value a later round widens past the
# class (a Table here, an Array there) keeps the call as written.
class Table
  include Enumerable
  def initialize(rows) = @rows = rows
  def each(&b) = @rows.each(&b)
end
class Parser
  def initialize(headers) = @headers = headers
  def parse(s)
    rows = s.split(";").map { |r| r.split(",") }
    return Table.new(rows) if @headers
    rows
  end
end
def run(h)
  Parser.new(h).parse("a,b;c,d").map { |r| r.join("-") }
end
p run(false)
p run(true)
p Parser.new(true).parse("x,y").select { |r| r.size == 2 }
