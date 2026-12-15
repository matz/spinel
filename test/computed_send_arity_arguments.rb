# The receiver decides between an arity error and a miss. In either
# case Ruby has already run the argument, which may itself raise.
class Target
  attr_reader :value
  def empty = :unused
  def needs(a, b) = a + b
  def self.zero = :unused
end

def argument(fail)
  puts :argument
  raise "first" if fail
  42
end

def probe(o, name, fail = false)
  o.public_send(name, argument(fail))
rescue ArgumentError => e
  puts e.message
rescue NoMethodError
  puts :missing
rescue RuntimeError => e
  puts e.message
end

probe(Target.new, :empty)
probe(Target.new, :needs)
probe(Target.new, :value)
probe(Target.new, :absent)
probe(Target.new, :needs, true)
probe(Target, :zero)
