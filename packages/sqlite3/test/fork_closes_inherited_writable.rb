# spinel: not-cruby (checks Spinel's bundled sqlite3; the gem is not installed for the reference Ruby)
# A forked child closes the writable connections it inherits and leaves a
# closed or read-only one alone; the parent's stay open. The tracker holds
# each Database itself, not a WeakRef of it.
require "sqlite3"
SQLite3::ForkSafety.suppress_warnings!
db = SQLite3::Database.new(":memory:")
db.execute("create table t (a)")
gone = SQLite3::Database.new(":memory:")
gone.close
ro = SQLite3::Database.new(":memory:", readonly: true)
pid = fork do
  puts "child: writable closed=#{db.closed?} closed stays=#{gone.closed?} readonly closed=#{ro.closed?}"
  $stdout.flush
end
Process.wait(pid)
puts "parent: writable closed=#{db.closed?} readonly closed=#{ro.closed?}"
p db.execute("select count(*) from t")
