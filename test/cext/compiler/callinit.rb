require_relative "callinit"

class Parcel
  attr_reader :value
  def initialize(value)
    @value = block_given? ? yield(value) : value
    :ignored
  end
end

p InitCalls.build(Parcel, 4).value
item = InitCalls.build(Parcel, 7) { |v| v * 3 }
p item.value
begin
  InitCalls.build(Parcel, 1) { raise "from block" }
rescue RuntimeError => e
  p e.message
end

class Letter
  attr_reader :value
  def initialize(value, &block)
    @value = block ? block.call(value) : value
  end
end

p InitCalls.build(Letter, "a") { |s| s.upcase }.value

class Envelope
  def initialize
  end
end

begin
  InitCalls.build(Envelope, 1)
rescue ArgumentError => e
  p e.message
end

class Label
  attr_reader :value
  def initialize(value = "none")
    @value = value
  end
end

p InitCalls.blank(Label).value
p InitCalls.build(Label, "address").value
class Empty
end
p InitCalls.blank(Empty).class
begin
  InitCalls.build(Empty, 1)
rescue ArgumentError => e
  p e.message
end

class Package < Parcel
end
p InitCalls.build(Package, 2) { |v| v + 1 }.value

class Eight
  attr_reader :sum
  def initialize(a, b, c, d, e, f, g, h)
    @sum = a + b + c + d + e + f + g + h
  end
end
p InitCalls.octal(Eight, 2).sum

class Failure < StandardError
end
p InitCalls.blank(Failure).message
p InitCalls.build(Failure, nil).message
p InitCalls.build(Failure, 5).message
text = "message"
failure = InitCalls.build(Failure, text)
p failure.message.equal?(text)
p InitCalls.reset(InitCalls.build(Failure, "old")).message
p InitCalls.reset(Failure.new("old")).message
frozen = Failure.new("old").freeze
begin
  InitCalls.reset(frozen)
rescue FrozenError => e
  p e.message
end
p frozen.message
begin
  raise failure
rescue Failure => e
  p e.message
end
begin
  InitCalls.octal(Failure, 1)
rescue ArgumentError => e
  p e.message
end

# main's own initialize is not Object's
def self.initialize(value) = value
p InitCalls.blank(Object).class
begin
  InitCalls.build(Empty, 1)
rescue ArgumentError => e
  p e.message
end
