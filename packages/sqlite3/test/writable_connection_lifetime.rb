# spinel: not-cruby (checks the bundled fork tracker's bookkeeping)
require "sqlite3"

module SQLite3::ForkSafety
  def self.tracked_count = @databases.size
end

first = SQLite3::Database.new(":memory:")
initial = SQLite3::ForkSafety.tracked_count
8.times do
  db = SQLite3::Database.new(":memory:")
  raise "open did not register" unless SQLite3::ForkSafety.tracked_count == initial + 1
  raise "close must return the database" unless db.close.equal?(db)
  raise "database still open" unless db.closed?
  raise "close did not unregister" unless SQLite3::ForkSafety.tracked_count == initial
end
second = SQLite3::Database.new(":memory:")
readonly = SQLite3::Database.new(":memory:", readonly: true)

SQLite3::ForkSafety.suppress_warnings!
SQLite3::ForkSafety.discard
p [first.closed?, second.closed?, readonly.closed?]
readonly.close
