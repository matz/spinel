# An implicit conversion of an object that may be nil -- a method answering
# one early and nil otherwise -- converts nothing when it is nil, as CRuby
# does: an Integer slot (#to_int) raises CRuby's TypeError, and a String one
# (#to_str, #to_path) takes the nil as it takes a nil String, so `"id:" + q`
# raises and `join(q)` keeps its default. The conversion method is never
# called on nil.

class Cv
  def initialize(v); @v = v; end
  def to_int = @v
  def to_str = "s#{@v}"
  def to_path = "/dir/p#{@v}"
end

# #to_str answering a String it builds; #to_int answering nil or a number
class Cb
  def initialize(v); @v = v; end
  def to_str; s = +"b"; s << @v.to_s; s; end
  def to_int = @v > 5 ? nil : @v
end

# #to_path with a nil branch: a boxed answer its site checks
class Cp
  def initialize(v); @v = v; end
  def to_path = @v > 0 ? "/c#{@v}" : nil
end

def mk(n) = (return Cv.new(n) if n > 0; nil)
def mkb(n) = (return Cb.new(n) if n > 0; nil)
def mkp(n) = (return Cp.new(n) if n >= 0; nil)

class Holder
  attr_reader :it
  def initialize(n) = @it = mk(n)
end

def t1(l)
  yield
rescue TypeError => e
  p [l, e.class, e.message]
end

q = mk(0)
w = mk(1)

# #to_int: a held local and a call's answer
t1(:index) { p [5, 6][q] }
t1(:index_call) { p [5, 6, 7][mk(0)] }
t1(:index_ok) { p [5, 6][w] }
t1(:times) { p "ab" * q }
t1(:array_new) { p Array.new(q) }
t1(:first) { p [1, 2].first(q) }
t1(:round) { p 1.round(q) }
t1(:center) { p "ab".center(q) }
t1(:rotate) { p [1, 2, 3].rotate(q) }
t1(:fetch) { p [3, 4].fetch(q) }
t1(:take) { p [1, 2, 3].take(mk(0)) }
t1(:insert) { p [1, 2].insert(mk(0), 9) }
# a slot with rb_convert_type's wording keeps it for the object's nil
t1(:urandom) { p Random.urandom(q) }
t1(:urandom_ok) { p Random.urandom(w).size }
t1(:srand) { p srand(mk(0)) }
t1(:oint_answer) { p [5, 6, 7][mkb(0)] }
t1(:oint_answer_ok) { p [5, 6, 7][mkb(1)] }

# #to_str: raises where a nil String raises, keeps the default where nil is one
t1(:plus) { p "id:" + q }
t1(:plus_call) { p "id:" + mk(0) }
t1(:plus_ok) { p "id:" + w }
t1(:start_with) { p "x".start_with?(q) }
t1(:include) { p "abc".include?(q) }
t1(:index_of) { p "abc".index(q) }
t1(:count) { p "ab".count(mk(0)) }
t1(:handle_answer) { p "id:" + mkb(0) }
t1(:handle_answer_ok) { p "id:" + mkb(3) }
t1(:join) { p ["a", "b"].join(q) }
t1(:join_ok) { p ["a", "b"].join(w) }
t1(:split) { p "a b".split(mk(0)) }

# #to_path: a String answer and a boxed one
t1(:basename) { p File.basename(q) }
t1(:basename_ok) { p File.basename(w) }
t1(:file_join) { p File.join(mk(0), "y") }
t1(:boxed_path) { p File.basename(mkp(-1)) }
t1(:boxed_path_ok) { p File.basename(mkp(3)) }

# an attribute reader's answer
t1(:reader) { p "id:" + Holder.new(0).it }
t1(:reader_ok) { p [5, 6, 7][Holder.new(1).it] }
