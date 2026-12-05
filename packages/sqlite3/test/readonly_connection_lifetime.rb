require "sqlite3"

$collected = false

def report_collection
  proc { |_id| $collected = true }
end

def read_and_close
  db = SQLite3::Database.new(":memory:", readonly: true)
  ObjectSpace.define_finalizer(db, report_collection)
  raise "unexpected result" unless db.get_first_value("select 42") == 42
  db.close
end

8.times { read_and_close }
GC.start
p $collected
