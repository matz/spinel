# A boxed value that may hold a module or a class, called with a name a
# number answers too (truncate, round, floor, ceil with a digit count),
# runs the class method of the module or class it holds. The boxed fast
# path for the name took the number's arm alone, so `adapter.truncate(t)`
# on a module held in an ivar ran Float#truncate on the module and raised
# TypeError.
module RfSqlite
  def self.truncate(table) = "DELETE FROM #{table}"
  def self.round(n) = "round #{n}"
end

class RfPg
  def self.floor(n) = "floor #{n}"
  def self.ceil(n) = "ceil #{n}"
end

module RfStore
  def self.adapter = @adapter
  def self.adapter=(a)
    @adapter = a
  end
end

RfStore.adapter = RfSqlite
puts RfStore.adapter.truncate("posts")
puts RfStore.adapter.round(2)

vals = [RfSqlite, RfPg, 3.14159, 1234]
vals.each do |v|
  if v == RfSqlite then p v.truncate("t")
  elsif v == RfPg then p [v.floor(1), v.ceil(2)]
  else p [v.truncate(2), v.round(-1), v.floor(1), v.ceil(1)]
  end
end
