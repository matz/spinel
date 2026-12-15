# a Class with a singleton to_str converts in a String slot; one without raises

def try
  yield
rescue TypeError => e
  puts "TypeError: #{e.message}"
end

class Foo
  def self.to_str = "Foo"
end
class Bar
  def self.to_str = "zz"
end
module Mod
  def self.to_str = "Mo"
end
foo = [Foo, 1].first
bar = [Bar, 1].first
mod = [Mod, 1].first
klass = [String, 1].first
try { p "Foox".start_with?(foo) }
try { p "Barq".start_with?(bar) }
try { p "qzz".end_with?(bar) }
try { p :Mox.start_with?(mod) }
try { p "Stringx".start_with?(klass) }
try { p File.join("a", bar) }
try { p ENV[bar] }
