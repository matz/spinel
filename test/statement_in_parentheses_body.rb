# A declaration in parentheses in a class body, or in a hook of a module, is the declaration itself
module Trackable
  def self.prepended(base) = (base.singleton_class.prepend(ClassSide))
  module ClassSide
    def create(*args) = super.tap { |o| created << o.id }
    def created = @created ||= []
  end
  def save = "[#{super}]"
end

module Named
  def self.included(base) = (base.extend(ClassSide))
  module ClassSide
    def label = "named #{name}"
  end
end

class Record
  prepend Trackable
  (include Named)
  ((attr_reader :id))
  (include Comparable; LIMIT = 3)
  def self.create(*) = new(*)
  def initialize(id) = @id = id
  def <=>(other) = id <=> other.id
  def save = "saved #{@id}"
  (private def secret = 1)
end
a = Record.create(1)
b = Record.create(2)
p a.save, Record.created, Record.label, a < b, Record::LIMIT
begin
  a.secret
rescue NoMethodError
  puts "private"
end

# The value of the body is that of its last statement
p((class Record; (5; 6); end))
p((class Record; (); end))

class Settings
  class << self
    (attr_accessor :level)
  end
end
Settings.level = 4
p Settings.level
