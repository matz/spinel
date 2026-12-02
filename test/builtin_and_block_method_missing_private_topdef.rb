# Reopened builtin classes with method_missing and explicit-receiver calls with
# literal blocks must dispatch to method_missing for private top-level defs and
# missing names, while nil and other classes without method_missing keep the
# private-method NoMethodError.

def pv = :top
def pub = :top_pub
public :pub

class Integer
  def method_missing(n, *a)
    block_given? ? [:imm, n, a, yield] : [:imm, n, a]
  end
end

class TrueClass
  def method_missing(n, *a)
    block_given? ? [:tmm, n, a, yield] : [:tmm, n, a]
  end
end

class K
  def method_missing(n, *a)
    block_given? ? [:kmm, n, a, yield] : [:kmm, n, a]
  end
end

def tr
  p yield
rescue NoMethodError => e
  puts e.message
end

# 1. Reopened Integer#method_missing on literal, computed, nullable, and boxed receivers
tr { 1.pv }
tr { 1.nope }
tr { 1.pv(2) { 9 } }
tr { (1 + 2).pv }
tr { 1.pub }
tr { 1.send(:pv) }
tr { 1.public_send(:pv) }
ni = ARGV.size > 5 ? 1 : nil
tr { ni.pv }
tr { [1, "a"][0].pv }
tr { [1, "a"][1].pv }
tr { "a".pv }

# 2. Reopened TrueClass#method_missing vs FalseClass without method_missing
tr { true.pv }
tr { true.pv { 5 } }
tr { false.pv }
tr { (ARGV.size < 5).pv }
tr { (ARGV.size > 5).pv }

# 3. User class with method_missing + private top-level def + literal block
tr { K.new.pv(1) { 9 } }
nk_nil = ARGV.size > 5 ? K.new : nil
tr { nk_nil.pv(1) { 9 } }
nk_obj = ARGV.size < 5 ? K.new : nil
tr { nk_obj.pv(1) { 9 } }

# 4. Mixed user class + reopened Integer conditional with literal block
def mixed_k_int(flag)
  x = flag ? K.new : 1
  x.pv(1) { 9 }
end
tr { mixed_k_int(true) }
tr { mixed_k_int(false) }

def mixed_k_int_nil(mode)
  x = mode == 0 ? K.new : (mode == 1 ? 1 : nil)
  x.pv(1) { 9 }
end
tr { mixed_k_int_nil(0) }
tr { mixed_k_int_nil(1) }
tr { mixed_k_int_nil(2) }
