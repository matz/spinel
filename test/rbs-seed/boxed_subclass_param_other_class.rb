# spinel: rbs-seed-run
# A seeded Hash, Array or String parameter a program subclass value can reach
# is taken boxed so the subclass keeps its class. The slot answers as the typed
# one does (test/rbs-seed/unboxed_param_other_class.rb, the same rows without
# a subclass): a Hash seed has no check, an Array seed raises the TypeError
# for a value that is no Array, a String seed the TypeError of its conversion.
class BH < Hash; end
class BA < Array; end
class BS < String; end
class TA; def to_ary = [9]; end
class TH; def to_hash = {z: 1}; end
class TS; def to_str = "ts"; end
class Other; end
#: (Hash[Symbol, Integer]) -> String
def take_hash(h) = h.class.to_s
#: (Array[untyped]) -> String
def take_array(a) = a.class.to_s
#: (String) -> String
def take_string(s) = s.class.to_s
#: (Hash[Symbol, Integer]?) -> String
def take_nh(h) = h.class.to_s
def try(label)
  puts "#{label} #{yield}"
rescue TypeError => e
  puts "#{label} TypeError: #{e.message}"
end
try("bh") { take_hash([BH[a: 1], 0][0]) }
try("ba") { take_array([BA.new, 0][0]) }
try("bs") { take_string([BS.new("x"), 0][0]) }
try("h") { take_hash([{a: 1}, 0][0]) }
try("h nil") { take_hash([nil, 0][0]) }
try("h to_hash") { take_hash([TH.new, 0][0]) }
try("h other") { take_hash([Other.new, 0][0]) }
try("h int") { take_hash([5, 0][0]) }
try("a to_ary") { take_array([TA.new, 0][0]) }
try("a nil") { take_array([nil, 0][0]) }
try("a other") { take_array([Other.new, 0][0]) }
try("s to_str") { take_string([TS.new, 0][0]) }
try("s sym") { take_string([:sym, 0][0]) }
try("s nil") { take_string([nil, 0][0]) }
try("nh nil") { take_nh([nil, 0][0]) }
