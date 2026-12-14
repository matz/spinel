# A class that includes Comparable but defines no <=> of its own answers
# Object's: 0 for the same object, nil otherwise, so the operators and
# between? raise the Comparable ArgumentError for two distinct objects.
class R
  include Comparable
end

def try
  p yield
rescue ArgumentError => e
  puts "ArgumentError: #{e.message}"
end

a = R.new
b = R.new
try { a < b }
try { a <= b }
try { a > b }
try { a >= b }
try { a.between?(b, b) }
try { a.clamp(b, b) }
try { a < 1 }
try { a == b }
try { a < a }
try { a <= a }
try { a.between?(a, a) }
try { a.clamp(a, a).equal?(a) }
