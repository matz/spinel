# Hash() reaches a top-level to_hash once its def has run, and Object's
# conversions are not a BasicObject's.
class Plain; end
def convert(x) = Hash(x)
def try
  p yield
rescue TypeError => e
  puts e.message
end

try { Hash(Plain.new) }
[Plain.new, "s", 3].each { |x| try { convert(x) } }
if ARGV.size < 3
  def to_hash = { ok: 1 }
end
try { Hash(Plain.new) }
[Plain.new, "s", 3].each { |x| try { convert(x) } }

class Object
  def to_int = 7
end
try { Hash(BasicObject.new) }
[BasicObject.new, Object.new].each do |x|
  try { convert(x) }
  try { Integer(x) }
end
