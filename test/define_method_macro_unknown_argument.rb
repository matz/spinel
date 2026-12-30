# A class macro whose define_method's block reads an argument that is not a
# literal: self, a constant, a call. It is evaluated once, where the call
# stands, and every method made reads that object.
class Base
  def self.options(opts)
    define_method(:options) { super().merge(opts) }
  end

  def self.owner(value)
    define_method(:owner) { value }
  end

  def self.pair(*values)
    define_method(:first_value) { values }
    define_method(:last_value) { values }
  end

  def self.named(name, **rest)
    define_method(name) { rest }
  end

  def self.checked(opts)
    kept = opts[:owner]
    opts = 3 if opts[:level] == 1
    define_method(:state) { [kept, opts] }
  end

  def options = { level: 0 }
end

$count = 0
def tick
  $count += 1
  puts "tick #{$count}"
  $count
end

class First < Base
  options escape: :html, owner: self, kind: Comparable
  owner self
  pair tick, [tick]
  named :extra, by: self, size: $count
  checked owner: self, level: 1
  puts "body"
end

class Second < Base
  options level: tick
  owner First
  checked owner: self, level: 2
end

first = First.new
p first.options, first.owner, first.extra, first.state
p first.first_value, first.first_value.equal?(first.last_value)
first.first_value[1] << 5
p First.new.last_value
p Second.new.options, Second.new.owner, Second.new.state
p Base.new.options, $count
