# A `new` that may run before the class body has reached its initialize goes through a version entry, which hands its
# arguments on. The parameter behind it is declared Array[Integer], but the widening for a C extension took the entry's
# own one for undeclared, made it the general Array, and refused the caller's Array[Integer] as a copy.
# spinel: rbs-seed-check-sqlite3
require "sqlite3"
class SeedEntryLay
  def initialize = @free = (0...20).to_a
  def lay(first)
    dead = @free.pop(2)
    dead[1] = first
    SeedEntryDeal.new(0, [1], [2] + @free, dead)
  end
end
class SeedEntryDeal
  SeedEntryLay.new.lay(7) if ARGV.size > 3
  def initialize(dealer, faces, live, dead, seed: 0)
    @dealer = dealer
    @faces = faces
    @live = live
    @dead = dead
    @seed = seed
  end
  def call(_name) = @dead
end
db = SQLite3::Database.new(":memory:")
db.execute("create table t (a integer, b integer)")
deal = SeedEntryLay.new.lay(7)
db.execute("insert into t values (?, ?)", deal.call(:dead))
p db.execute("select a, b from t")
p deal.call(:dead)
