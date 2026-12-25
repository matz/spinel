# An index of a String or a Symbol whose type is known only at run time: true,
# false, a Hash, a Class or an object without to_int is a TypeError, and an
# object with to_int is its Integer.
class Second
  def to_int = 1
end

def try
  p yield
rescue TypeError => e
  puts e.message
end

def pick(c) = c ? :abc : nil

sym = [:abc, 1].first
str = ["abc", 1].first
maybe = pick(true)
[{ a: 1 }, true, false, String, Object.new, Second.new, 1, 9, "b", 0..1].each do |k|
  try { sym[k] }
  try { str[k] }
  try { maybe[k] }
end
try { sym[true] }
try { str[{ a: 1 }] }
try { sym.slice(false) }
try { str.slice({ "b" => 1 }) }
