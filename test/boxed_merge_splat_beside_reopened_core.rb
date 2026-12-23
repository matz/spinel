# merge(*args) on a boxed Hash, in a method itself named merge, where the
# program gives a builtin class a method of its own (json's to_json, here
# Integer#zork): the class dispatch's default spreads the list into the Hash

class Integer
  def zork = 1
end
class ToHash
  def to_hash = { "t" => 9 }
end
class W
  def initialize(c) = @config = c
  def merge(*args) = @config.merge(*args)
  def side = @config.merge(*list)
  def list
    puts "once"
    [{ "s" => 1 }]
  end
end

def try
  p yield
rescue NoMethodError, TypeError => e
  puts "#{e.class}: #{e.message}"
end

h = { "a" => 1 }
w = W.new(h)
try { w.merge }
try { w.merge({ "a" => 2 }) }
try { w.merge({ "a" => 2 }, { "b" => 3 }) }
try { w.merge({ "b" => 2 }, { "c" => 2 }, { "d" => 2 }, { "e" => 2 }, { f: 2 }) }
try { w.merge(ToHash.new) }
try { w.merge(nil) }
try { w.merge(1) }
try { w.side }
try { W.new(w).merge({ "z" => 2 }) }
try { W.new(nil).merge({ "a" => 2 }) }
try { W.new("str").merge({ "a" => 2 }) }
try { W.new(3).merge({ "a" => 2 }) }
p h
