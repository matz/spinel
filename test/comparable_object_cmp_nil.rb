# The program's own Object#<=> is the one a Comparable class without its
# own <=> answers: nil makes every comparison raise, the same object
# included, and Comparable#== false.
class Object
  def <=>(other) = nil
end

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
try { a >= b }
try { a < a }
try { a.between?(a, a) }
try { a.clamp(b, b) }
try { [a, b].sort.size }
try { a == b }
try { a <=> b }
