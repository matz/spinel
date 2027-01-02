# `x.method(:zone)` where x may be a class asks whether the class has its `zone` yet. It is the only reader of what the
# run records of that: the other question is in a method nothing calls.
class Time
  def self.zone = :utc
end

class Ob
  def zone = :ob
end

def asked = defined?(Time.zone)

def taken(x)
  p x.method(:zone).call
rescue NameError => e
  p e.class
end

taken(Time)
taken(Ob.new)
taken(4)
