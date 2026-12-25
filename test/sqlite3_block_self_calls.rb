# spinel: not-cruby -- the reference Ruby may have no sqlite3 gem
require "sqlite3"

# A bare call in a block handed to a gem's method is a call on self: a private
# method answers it, under a name of Enumerable's as well.
class Store
  def initialize(db) = @db = db
  def write(&) = @db.transaction(&)
end

class Shelf
  def initialize(store)
    @store = store
    @rows = { "a" => 1 }
  end

  def later(id)
    @store.write do
      row = find(id)
      puts row
    end
  end

  private

  def find(id) = "row #{@rows[id]}"
end

db = SQLite3::Database.new(":memory:")
Shelf.new(Store.new(db)).later("a")
begin
  Shelf.new(Store.new(db)).find("a")
rescue NoMethodError => e
  puts e.message
end

# A fresh Array that may reach the extension: what the compiler writes to hand
# it over is no call for a method_missing.
class Object
  def pair(left, right) = [left.to_s, right.to_s].compact
end

class Hook
  def method_missing(name, *args)
    puts "missing #{name}"
    args
  end

  def respond_to_missing?(_name, _all = false) = true
end

p db.execute("SELECT ?, ?", 1.pair("a", "b"))
p Hook.new.pair("a", "b")
p Hook.new.other(1)
