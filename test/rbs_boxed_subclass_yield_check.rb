# spinel: needs-rbs-parser
# spinel: not-cruby -- Spinel enforces boxed RBS String and Array parameter checks at run time, including in spliced yielding methods.

class MyStr < String; end
class MyArr < Array; end

class TS
  def to_str = "ok"
end

class BadTS
  def to_str = 123
end

#: (String) -> String
def f_boxed(s) = s.upcase

#: (String) -> String
def f_boxed_clos(s) = -> { s.upcase }.call

#: (Array[Integer]) -> Integer
def with_arr(a)
  yield a
end

#: (String) -> String
def with_str(s)
  yield s
end

class Holder
  #: (Array[Integer]) -> Integer
  def run_arr(a)
    yield a
  end
end

class Parent
  #: (Array[Integer]) -> Integer
  def pass_arr(a)
    yield a
  end
end

class Child < Parent
  #: (Array[Integer]) -> Integer
  def pass_arr(a)
    super
  end
end

def try_it
  p yield
rescue TypeError => e
  puts "TypeError: #{e.message}"
end

try_it { f_boxed(MyStr.new("a")) }
try_it { f_boxed(TS.new) }
try_it { f_boxed([TS.new, "b"][0]) }
try_it { f_boxed_clos(MyStr.new("c")) }
try_it { f_boxed_clos(TS.new) }
try_it { f_boxed(123) }
try_it { f_boxed(BadTS.new) }
try_it { with_arr(MyArr.new([1, 2])) { |x| x.size } }
try_it { with_arr([123, [1]][0]) { |x| x.class } }
try_it { with_str(MyStr.new("hi")) { |x| x.upcase } }
try_it { with_str(TS.new) { |x| x.upcase } }
try_it { with_str([99, "z"][0]) { |x| x.class } }
h = Holder.new
try_it { h.run_arr(MyArr.new([1, 2, 3])) { |x| x.size } }
try_it { h.run_arr([456, [1]][0]) { |x| x.class } }
ch = Child.new
try_it { ch.pass_arr(MyArr.new([1, 2, 3, 4])) { |x| x.size } }
try_it { ch.pass_arr([789, [1]][0]) { |x| x.class } }
