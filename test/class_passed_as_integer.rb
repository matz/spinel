# A class passed where an Integer is wanted raises TypeError: it was read as
# the number the compiler knows the class by.
class Mine
  def at(*args) = :mine
end
module Mod; end

def try
  p yield
rescue TypeError => e
  puts e.message
end

v = [Mine, Mod][ARGV.size]
a = [3, 4]
try { a.at(v) }
try { a[v] }
try { a[0, v] }
try { a.first(v) }
try { a.last(v) }
try { a.take(v) }
try { a.drop(v) }
try { a.rotate(v) }
try { a.fetch(v) }
try { a.values_at(v) }
try { a.sample(v) }
try { a * v }
try { "abc"[v] }
try { "a" * v }
try { a.at([Mod, Mine][ARGV.size]) }

# on a boxed receiver
[[3, 4], Mine.new].each do |r|
  try { r.at(v) }
  try { r.at(Mine) }
end
[[3, 4], "abc"].each do |r|
  try { r[v] }
  try { r * v }
end
