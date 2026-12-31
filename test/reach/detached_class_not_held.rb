# `Dir.chdir(dir, &block)` gives the program no Dir to index: once the call is rewritten to hand its block on, the `Dir`
# it was written with stands nowhere, and an `x[k]` on a value that may be anything is no Dir's glob.
# absent: sp_dir_glob
class Table
  def initialize = @rows = []

  def insert(values)
    @rows << values
    @rows.size
  end
end

class Recorder
  def initialize(db) = @db = db
  def insert(title) = @db[:games].insert(title)
end

def cd(dir, &block)
  result = Dir.chdir(dir, &block)
  result
end

held = [{ games: Table.new }, 1, "x", Marshal.load(Marshal.dump({ :games => [], "n" => 3 }))]
p Recorder.new(held[0]).insert({ title: "first" })
p Recorder.new(held[0]).insert({ title: "second" })
p held[3]["n"]
p cd("/") { |path| path.size }
