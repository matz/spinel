# A void / always-raising call on a non-object receiver (such as :q.send(:v),
# a reopened builtin method, or a class method) used as the value of a block
# yielded into a typed or boxed slot must not leave a void C expression.

def v = raise("x")
def vp = puts("vp_ran")
def w = [1, :a]

class C
  def self.r = raise("cr")
end

class Integer
  def ir = raise("ir")
end

def tr_poly = yield rescue $!.message
def tr_int = yield rescue 99
def tr_str = yield rescue $!.message

p tr_poly { w }
p tr_poly { :q.send(:v) }
p tr_poly { :q.send(:vp) }
p tr_poly { C.r }
p tr_poly { 1.ir }

p tr_int { 42 }
p tr_int { :q.send(:v) }
p tr_int { C.r }
p tr_int { 1.ir }

p tr_str { "ok" }
p tr_str { :q.send(:v) }
p tr_str { C.r }
p tr_str { 1.ir }
