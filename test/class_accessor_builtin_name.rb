# A class-level reader named as a builtin method (count, hash, object_id) and called without a receiver is the reader.
class Account
  class << self
    attr_accessor :count, :names
    def open(...) = new(...).tap { |o| self.count = (count || 0) + 1; (self.names ||= []) << o.name }
  end
  attr_reader :name
  def initialize(name, times: 1) = @name = name * times
end
Account.open("a")
Account.open("b", times: 2)
p Account.count, Account.names

class Tally
  class << self
    attr_accessor :count
  end
  def self.bump
    n = count || 0
    self.count = n + 1
  end
  def self.next_count = count ? count + 1 : 0
  def self.reset = self.count = nil
end
class SubTally < Tally; end
p Tally.next_count
Tally.bump
p Tally.bump, Tally.next_count, SubTally.count, SubTally.bump, Tally.count
Tally.reset
p Tally.next_count

module Ids
  class << self
    attr_accessor :hash, :object_id
    def go
      self.hash = (hash || 5) * 2
      self.object_id = object_id ? "again" : "id"
      [hash, object_id]
    end
    def in_block = [1, 2].map { |x| (hash || 0) + x }
  end
end
p Ids.go, Ids.go, Ids.in_block
