# A rescue modifier whose fallback is a call no method answers, beside a
# typed value.
class A
  def self.s = 5
  def self.name_of = "a"
  def self.rate = 1.5
  def self.list = [1, 2]
  def self.boom = raise("boom")
end
p((A.s rescue A.new.s))
x = (A.s rescue nil.zz)
p x + 1
p((A.name_of rescue A.new.name_of))
p((A.rate rescue nil.zz))
p((A.list rescue nil.zz))
p((A.s rescue nil.a = 1))
p((A.s rescue 5.zz(1)))

def try
  p yield
rescue NoMethodError => e
  puts e.message
end
try { (Integer("x") rescue nil.zz) }
try { (A.boom rescue A.new.s) }
