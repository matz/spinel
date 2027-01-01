class Box
  def take(f, offset: 0) = [f, offset]
  alias unpack take
  alias unpack1 take
end

def text(x)
  puts "read #{x}"
  x
end

def count(n)
  puts "read #{n}"
  n
end

def show
  p yield
rescue ArgumentError => e
  p e.message
end

p Box.new.unpack("x", offset: 2)
p Box.new.unpack1("x")
show { "abc".unpack("C*", offset: 1) }
show { "abc".unpack1("C", offset: 1) }
show { "abc".unpack("C*", offset: 1, bogus: 2) }
show { "abc".unpack1("C", bogus: 1, offset: 1) }
show { "abc".unpack("C*", bogus: 2) }
show { "abc".unpack("C*", bogus: 1, other: 2) }
show { text("abc").unpack(text("C*"), offset: count(1), bogus: count(2)) }
show { "abc".unpack("C*", "with space": 1) }
show { "abc".unpack("C*", bogus: 1, other: 2, bogus: 3) }
show { "abc".unpack("C*", "a\0b": 1, "a\0c": 2) }
show { "abc".unpack("C*", "offset\0": 1) }
show { "abc".unpack("C*", kkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkk: 1) }
show { "abc".unpack("C*", keyword1: 1, keyword2: 2, keyword3: 3, keyword4: 4, keyword5: 5, keyword6: 6, keyword7: 7, keyword8: 8, keyword9: 9, keyword10: 10, keyword11: 11, keyword12: 12, keyword13: 13, keyword14: 14, keyword15: 15, keyword16: 16, keyword17: 17, keyword18: 18, keyword19: 19, keyword20: 20, keyword21: 21, keyword22: 22, keyword23: 23, keyword24: 24, keyword25: 25, keyword26: 26, keyword27: 27, keyword28: 28, keyword29: 29, keyword30: 30, keyword31: 31, keyword32: 32, keyword33: 33, keyword34: 34, keyword35: 35, keyword36: 36, keyword37: 37, keyword38: 38, keyword39: 39, keyword40: 40, keyword41: 41, keyword42: 42, keyword43: 43, keyword44: 44, keyword45: 45, keyword46: 46, keyword47: 47, keyword48: 48, keyword49: 49, keyword50: 50, keyword51: 51, keyword52: 52, keyword53: 53, keyword54: 54, keyword55: 55, keyword56: 56, keyword57: 57, keyword58: 58, keyword59: 59, keyword60: 60) }
