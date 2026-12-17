# A method a reopened builtin class defines, then a later reopening's def
# of the name under a run-time condition: a call between the two finds the
# program's first def, not the builtin's, and one after it the def whose
# branch ran; with neither run (both under a condition) the builtin's
# method answers.
class Array
  def each
    yield self[0]
  end
end
[3, 4].each { |e| p e }
class Array
  unless ARGV.size < 100 then def each() = ->(v) { v } end
end
[5, 6].each { |e| p e }
p [7, 8].first
class Array
  def first = :late if ARGV.size < 100
end
p [7, 8].first
class String
  def upcase = "UP"
end
p "a".upcase
class String
  def upcase = 1 unless ARGV.size < 100
end
p "b".upcase
class Array
  def last = :l1 if ARGV.size > 100
end
p [1, 2].last
class Array
  def last = :l2 if ARGV.size > 200
end
p [1, 2].last
