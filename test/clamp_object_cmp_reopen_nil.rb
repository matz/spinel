# Integer#clamp and Float#clamp with bounds of the program's class, under a
# program Object#<=> that answers nil: the bounds and the receiver compare
# as CRuby's Comparable does, each comparison failing with ArgumentError.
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

try { 1.clamp(R.new, R.new) }
try { 1.5.clamp(R.new, R.new) }
try { 1.clamp(0, R.new) }
try { 1.between?(R.new, R.new) }
try { 5.clamp(1, 3) }
