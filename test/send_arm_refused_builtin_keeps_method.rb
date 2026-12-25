# A send of a run-time name on a value that may be a builtin module: a count of arguments the builtin's call is not
# written for leaves the program's own method of the name reachable.
class Doc
  def dump(*a) = [:dump, a]
  def open(*a) = [:open, a]
end

on = [Doc.new, Marshal, IO][ARGV.size]
name = %i[dump open][ARGV.size]
args = [1, 2].first(2)

p on.send(name, 1, 2)
p on.send(name, *args)
p on.send(name, *args.first(ARGV.size))

other = %i[open dump][ARGV.size]
p on.send(other, 1, 2)
p on.send(other, *args)
