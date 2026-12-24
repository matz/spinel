# Defs under run-time conditions, none of which ran, in a class whose
# superclass has a method of the name: the call runs that method, a class of
# the program or a builtin one

class P
  def size = 9
  def each_two = yield(1, 2)
  def kw(a, b: 1) = [a, b]
  def opt(a, b = 7) = [a, b]
  private def hid = :hid
  def callhid = hid
end

class M < P; end

class D < M
  def size = 2 if ENV["SPINEL_TEST_UNSET_VARIABLE"]
  def size = 3 if ENV["SPINEL_TEST_UNSET_VARIABLE_2"]
  def each_two = 1 if ENV["SPINEL_TEST_UNSET_VARIABLE"]
  def each_two = 2 if ENV["SPINEL_TEST_UNSET_VARIABLE_2"]
  def kw(a, b: 2) = 1 if ENV["SPINEL_TEST_UNSET_VARIABLE"]
  def kw(a, b: 3) = 2 if ENV["SPINEL_TEST_UNSET_VARIABLE_2"]
  def opt(a) = 1 if ENV["SPINEL_TEST_UNSET_VARIABLE"]
  def opt(a, b, c) = 2 if ENV["SPINEL_TEST_UNSET_VARIABLE_2"]
  def hid = 1 if ENV["SPINEL_TEST_UNSET_VARIABLE"]
  def hid = 2 if ENV["SPINEL_TEST_UNSET_VARIABLE_2"]
end

d = D.new
p d.size, d.each_two { |a, b| a + b }, d.kw(1, b: 5), d.kw(1), d.opt(1), d.callhid

class A < Array
  def size = 2 if ENV["SPINEL_TEST_UNSET_VARIABLE"]
  def last = 2 if ENV["SPINEL_TEST_UNSET_VARIABLE"]
  def last = 3 if ENV["SPINEL_TEST_UNSET_VARIABLE_2"]
end
p A.new([1, 2, 4]).size, A.new([1, 2, 4]).last

class S < String
  def upcase = "a" if ENV["SPINEL_TEST_UNSET_VARIABLE"]
  def upcase = "b" if ENV["SPINEL_TEST_UNSET_VARIABLE_2"]
end
p S.new("x").upcase

class H < Hash
  def fetch(k) = 1 if ENV["SPINEL_TEST_UNSET_VARIABLE"]
  def fetch(k) = 2 if ENV["SPINEL_TEST_UNSET_VARIABLE_2"]
end
h = H.new
h[:k] = 5
p h.fetch(:k)

class E < StandardError
  def message = "a" if ENV["SPINEL_TEST_UNSET_VARIABLE"]
  def message = "b" if ENV["SPINEL_TEST_UNSET_VARIABLE_2"]
end
p E.new("own").message

# an arm that ran is the method, here and in a subclass
class R < Array
  def size = 2 if ENV["SPINEL_TEST_UNSET_VARIABLE"]
  def size = 30 unless ENV["SPINEL_TEST_UNSET_VARIABLE_2"]
end
class R2 < R; end
p R.new([1]).size, R2.new([1]).size

# no superclass has the name
class N < Array
  def zap(a) = 1 if ENV["SPINEL_TEST_UNSET_VARIABLE"]
  def zap(a) = 2 if ENV["SPINEL_TEST_UNSET_VARIABLE_2"]
end
begin
  N.new.zap(1)
rescue NoMethodError => e
  puts e.message
end
