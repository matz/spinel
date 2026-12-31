# Array[Array[String]] is a table of string rows, as Integer and Float rows are.
def fields(text)
  text.lines.map { |line| line.chomp.split(":") }
end

rows = fields("Host:a\nFrom:b\nTo:c\n")
puts rows.length
puts rows[0][0].downcase
puts rows[-1][1]
p rows[9]
p rows
rows.each { |name, value| puts "#{name}=#{value}" }
rows.each { |row| puts row.join("/") }

# a second name sees the change
other = rows
other << ["Cc", "d"]
other[0][1] = "z"
puts rows.length
puts rows[0].join(",")

# built by hand, starting empty, with an empty row
table = []
p table
table << ["x"]
table << []
table[1] << "late"
p table
p table.first
p table.last

# a mixed list stays boxed
mixed = [["a", "b"], [1, 2]]
p mixed
mixed << ["c", 3]
p mixed.last

# so does one with nil in it
gaps = [["a"], nil, ["b", nil]]
p gaps
p gaps[1].nil?

# a row takes another kind of value
odd = [["a"], ["b"]]
odd.each { |row| row << 1 }
p odd

# held by an object
class Headers
  def initialize = @rows = []
  def add(name, value) = @rows << [name, value]
  def names = @rows.map { |row| row[0].upcase }
  def rows = @rows
end
headers = Headers.new
p headers.names
headers.add("a", "1")
headers.add("b", "2")
p headers.names
p headers.rows

# a copy, a second name and a define_method block all reach the same rows
def copied
  rows = fields("a:b\nc:d\n")
  copy = rows.dup
  copy[0] = ["new"]
  copy[1][0] << "!"
  p rows, copy
end

def poked
  rows = fields("a:b\n")
  same = rows
  same[0] = [1, 2]
  p rows
end

class Tables
  def self.rebound
    rows = ["a:b"].map { |l| l.split(":") }
    define_method(:rebind) { rows = [[1, 2]] }
    new.rebind
    rows
  end
end
copied
poked
p Tables.rebound
# A Range reads a table, even when the same method also receives one row.
def show_rows(value)
  p value
end

rows = [["a", "b"], ["c"]]
show_rows(rows[0])
show_rows(rows[0..0])
