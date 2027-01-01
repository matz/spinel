# A row of a table of Arrays, handed to a method that stores another kind into it, is the caller's own row.
def push_at(m) = m << "x"
def at(t) = push_at(t[0])
rows = [[9], [8]]
p at(rows)
p rows

def push_first(m) = m << "y"
def first(t) = push_first(t.first)
firsts = [[1.5]]
p first(firsts)
p firsts

# through a local
def push_named(m) = m << :z
def named(t)
  row = t[1]
  push_named(row)
  row
end
names = [[1], [2]]
p named(names)
p names

# rows added later, and one shared with a local
def push_last(m) = m << nil << "w"
def last(t) = push_last(t.last)
more = [[1]]
more << [2]
row = [3]
more << row
last(more)
p more, row

# a table an instance variable holds
class Table
  def initialize = @rows = [[1.5], [2.5]]
  def add = push(@rows[1])
  def push(m) = m << :s
  attr_reader :rows
end
t = Table.new
p t.add
p t.rows
