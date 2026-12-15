def try
  yield
rescue TypeError => e
  puts "TypeError: #{e.message}"
end

klass = [String, 1].first
mod = [Comparable, 1].first
try { p "Stringx".start_with?(klass) }
try { p "xString".end_with?(klass) }
try { p "Comparablex".start_with?(mod) }
try { p "xComparable".end_with?(mod) }
try { p :Stringx.start_with?(klass) }
try { p :xString.end_with?(mod) }
try { p "Stringx".start_with?("Str", klass) }
try { p "Stringx".start_with?("Str", mod) }
try { p "abc".start_with?("a", klass) }
try { p "abc".end_with?("x", klass) }

class Foo
  def self.to_str = "Foo"
end
class Bar
  def self.to_str = "zz"
end
foo = [Foo, 1].first
bar = [Bar, 1].first
try { p "Foox".start_with?(foo) }
try { p "Barq".start_with?(bar) }
try { p "qzz".end_with?(bar) }
try { p "ab" + bar }
try { p File.join("a", bar) }
try { p ENV[bar] }
