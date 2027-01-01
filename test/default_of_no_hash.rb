# `default` is Hash's own: another object has none, and its receiver runs.
def try
  p yield
rescue NoMethodError => e
  puts e.message
end
Pair = Struct.new(:a, :b)
class Point; end
def loud = (puts "ran"; 5)
try { 5.default }
try { 1.5.default }
try { "a".default }
try { :a.default }
try { [1].default }
try { (1..2).default }
try { true.default }
try { nil.default }
try { Pair.new(1, 2).default }
try { Point.new.default }
try { Time.at(0).utc.default }
try { loud.default }
x = nil
p x&.default

# a Hash's, also of one that nothing was ever stored in, and a class's own
h = {}
p({}.default, h.default, Hash.new.default, Hash.new(3).default, { a: 1 }.default)
def empty = {}
p empty.default
class Own
  def default = :own
end
p Own.new.default
