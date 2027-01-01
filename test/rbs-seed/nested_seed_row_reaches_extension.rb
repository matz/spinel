# The rows of a table a seed declares Array[Array[Integer]] are built at the seed's kind. What a program hands a C
# extension is widened to the general Array where it is made, and a call on an unknown value may reach a row here. The
# widening took the row's `[]` and the seed took it back, each round: 128 rounds, and types that never settled.
# spinel: rbs-seed-check-sqlite3
require "sqlite3"
class SeedRound
  def initialize = @calls = Array.new(4) { [] }
  def call(seat, value)
    keep(@calls[seat], value)
  end
  def line(seat) = ["hand", *@calls[seat]].join(",")

  private

  def keep(calls, value)
    place = calls.index(value - 1)
    place.nil? ? calls << value : calls[place] = value
  end
end
db = SQLite3::Database.new(":memory:")
db.execute("create table t (a text)")
round = SeedRound.new
round.call(1, 1)
round.call(1, 2)
round.call(2, 5)
db.execute("insert into t values (?)", [round.line(1)])
p db.execute("select a from t")
p round.line(2)
