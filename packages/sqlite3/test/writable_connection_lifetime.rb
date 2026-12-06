require "sqlite3"

$collected = false

def report_collection
  proc { |_id| $collected = true }
end

def open_and_close
  db = SQLite3::Database.new(":memory:")
  ObjectSpace.define_finalizer(db, report_collection)
  raise "close must return the database" unless db.close.equal?(db)
  raise "database still open" unless db.closed?
end

first = SQLite3::Database.new(":memory:")
8.times { open_and_close }
GC.start
p $collected
second = SQLite3::Database.new(":memory:")
readonly = SQLite3::Database.new(":memory:", readonly: true)

SQLite3::ForkSafety.suppress_warnings!
SQLite3::ForkSafety.discard
p [first.closed?, second.closed?, readonly.closed?]
readonly.close
