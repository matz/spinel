# Where the program takes a Method of :initialize, each initialize answers its
# last value. In an exception's initialize that value is often `super`, which
# answers the exception as Exception#initialize does: the C once returned the
# message's bytes from a function whose result is the exception, and did not
# compile.

class Invalid < StandardError
  def initialize(record)
    @record = record
    super("Validation failed")
  end
end

class Quiet < StandardError
  def initialize
    super
  end
end

class Named < StandardError
  def initialize(message = "named")
    super
  end
end

class Kept < StandardError
  attr_reader :answer
  def initialize(message)
    @answer = super(message)
  end
end

class Plain
  def initialize(a, b = 1)
    @a = a
  end
end

p Plain.instance_method(:initialize).parameters

begin
  raise Invalid.new(3)
rescue => e
  puts e.message
end

begin
  raise Quiet
rescue => e
  puts e.class
  puts e.message
end

begin
  raise Named
rescue => e
  puts e.message
end

k = Kept.new("kept")
p k.answer.equal?(k)
p k.message
m = k.method(:initialize)
p m.call("again").equal?(k)
p k.message
