# A method whose body holds a def (under a condition that never holds) and
# that is called with values of two types: the later top-level def of the
# name is the one in force, as no call ran the inner def.
def normalize(value)
  (def classify(a0) = true) if ARGV.size > 99; if value.is_a?(String)
  end
end
p normalize(42)
def classify(value)
  if value.is_a?(String)
  end
end
normalize([nil]) if ARGV.size > 99
p classify(99)

def shape(v)
  def kind = :inner if v.nil?
  v.is_a?(Integer) ? :int : :other
end
def kind = :outer
p shape(1), shape("s"), kind
p shape(nil), kind
