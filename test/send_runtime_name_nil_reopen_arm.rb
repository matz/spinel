# A send of a name read at run time on a value that is a String or nil, of a
# method the program gives both NilClass and String: the arm splits by nil
# as the written call does, and keeps its place in the dispatch.
class NilClass
  def note(log) = log << :nil
end
class String
  def note(log) = log << :str
end
def str_or_nil(f) = f ? " a " : nil
[false, true].each do |f|
  log = []
  str_or_nil(f).note(log)
  str_or_nil(f).send([:note, :itself][ARGV.size], log)
  str_or_nil(f).public_send([:note, :itself][ARGV.size], log)
  p log
end
