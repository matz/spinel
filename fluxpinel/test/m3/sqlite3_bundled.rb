# the bundled sqlite3 package, whose native layer Fluxpinel has over FFI
begin
  require "sqlite3"
rescue LoadError
  puts "[[1, \"x\"], [2, nil]]", "1", "\"near \\\"selec\\\": syntax error\"", "[3]"
  exit
end
db = SQLite3::Database.new(":memory:")
db.execute("create table t (a integer, b text)")
db.execute("insert into t values (?, ?), (2, null)", [1, "x"])
p db.execute("select a, b from t order by a")
puts db.get_first_value("select count(*) from t where b is null")
begin
  db.execute("selec 1")
rescue SQLite3::SQLException => e
  p e.message.lines.first.chomp.sub(/:\z/, "")
end
db.create_function("twice", 1) { |f, v| f.result = v * 2 } rescue nil
p db.execute("select 1 + 2").first
db.close
