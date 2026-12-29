# A Hash default block or closure created during initialize (directly or via
# a helper method on self) must observe later ivar writes in initialize.

class ValBox
  def initialize(n, out)
    @n = 1
    out << table
    @n = n
  end

  def table
    Hash.new { |h, k| k + @n }
  end
end

class ValBoxDirect
  def initialize(n, out)
    @n = 1
    out << Hash.new { |h, k| k + @n }
    @n = n
  end

  def n = @n
end

class ValBoxPre
  def initialize(n, out)
    out << table
    @n = n
  end

  def table
    Hash.new { |h, k| k + @n }
  end
end

class ValBoxMethod
  def initialize(n, out)
    @n = 1
    out << table
    @n = n
  end

  def val = @n
  def table = Hash.new { |h, k| k + val }
end

class ValBoxProc
  def initialize(n, out)
    @n = 1
    out << ->(k) { k + @n }
    @n = n
  end
end

class ValBoxProcHelper
  def initialize(n, out)
    @n = 1
    out << make_fn
    @n = n
  end

  def make_fn = ->(k) { k + @n }
end

class Maker
  def self.make(&b) = b
  def self.make_hash(&b) = Hash.new(&b)
  def self.wrap_hash(&b) = self.make_hash(&b)
end

class ValBoxClassHelper
  def initialize(n, out)
    @n = 1
    out << Maker.make { |k| k + @n }
    @n = n
  end
end

def top_make_proc(&b) = b

class ValBoxTopHelper
  def initialize(n, out)
    @n = 1
    out << top_make_proc { |k| k + @n }
    @n = n
  end
end

class ValBoxSelfBlockHelper
  def save_block(&b) = b

  def initialize(n, out)
    @n = 1
    out << save_block { |k| k + @n }
    @n = n
  end
end

class Integer
  def int_save_block(&b) = b
end

class ValBoxBuiltinReopen
  def initialize(n, out)
    @n = 1
    out << 1.int_save_block { |k| k + @n }
    @n = n
  end
end

class ValBoxSend
  def save_b(&b) = b

  def initialize(n, out)
    @n = 1
    out << send(:save_b) { |k| k + @n }
    @n = n
  end
end

class ValBoxPublicSend
  def save_b(&b) = b

  def initialize(n, out)
    @n = 1
    out << public_send(:save_b) { |k| k + @n }
    @n = n
  end
end

class ValBoxAtExit
  def initialize(n)
    @n = 1
    at_exit { p [:at_exit, @n] }
    @n = n
  end
end

def fwd_make_hash(&b) = Hash.new(&b)
def fwd_make_hash_anon(&) = Hash.new(&)
def fwd_make_p(&b) = Proc.new(&b)
def fwd_reg_exit(&b) = at_exit(&b)

class ValBoxFwdHash
  def initialize(n, out)
    @n = 1
    out << fwd_make_hash { |h, k| k + @n }
    @n = n
  end
end

class ValBoxFwdHashAnon
  def initialize(n, out)
    @n = 1
    out << fwd_make_hash_anon { |h, k| k + @n }
    @n = n
  end
end

class ValBoxMakerHash
  def initialize(n, out)
    @n = 1
    out << Maker.make_hash { |h, k| k + @n }
    @n = n
  end
end

class ValBoxMakerWrapHash
  def initialize(n, out)
    @n = 1
    out << Maker.wrap_hash { |h, k| k + @n }
    @n = n
  end
end

class ValBoxFwdProcNew
  def initialize(n, out)
    @n = 1
    out << fwd_make_p { |k| k + @n }
    @n = n
  end
end

class ValBoxFwdAtExit
  def initialize(n)
    @n = 1
    fwd_reg_exit { p [:fwd_at_exit, @n] }
    @n = n
  end
end

class ValBoxInstFwdHash
  def make_hash(&b) = Hash.new(&b)

  def initialize(n, out)
    @n = 1
    out << make_hash { |h, k| k + @n }
    @n = n
  end
end

class ValBoxInstFwdHashAnon
  def make_hash(&) = Hash.new(&)

  def initialize(n, out)
    @n = 1
    out << make_hash { |h, k| k + @n }
    @n = n
  end
end

out = []
v = ValBox.new(2, out)
p [out[0][10], v.table[10]]

out2 = []
v2 = ValBoxDirect.new(2, out2)
p [out2[0][10], v2.n]

out3 = []
v3 = ValBoxPre.new(2, out3)
p [out3[0][10], v3.table[10]]

out4 = []
v4 = ValBoxMethod.new(2, out4)
p [out4[0][10], v4.table[10]]

out5 = []
ValBoxProc.new(2, out5)
p out5[0].call(10)

out6 = []
ValBoxProcHelper.new(2, out6)
p out6[0].call(10)

out7 = []
ValBoxClassHelper.new(2, out7)
p out7[0].call(10)

out8 = []
ValBoxTopHelper.new(2, out8)
p out8[0].call(10)

out9 = []
ValBoxSelfBlockHelper.new(2, out9)
p out9[0].call(10)

out10 = []
ValBoxBuiltinReopen.new(2, out10)
p out10[0].call(10)

out11 = []
ValBoxSend.new(2, out11)
p out11[0].call(10)

out12 = []
ValBoxPublicSend.new(2, out12)
p out12[0].call(10)

ValBoxAtExit.new(2)

out13 = []
ValBoxFwdHash.new(2, out13)
p out13[0][10]

out14 = []
ValBoxFwdHashAnon.new(2, out14)
p out14[0][10]

out15 = []
ValBoxMakerHash.new(2, out15)
p out15[0][10]

out16 = []
ValBoxMakerWrapHash.new(2, out16)
p out16[0][10]

out17 = []
ValBoxFwdProcNew.new(2, out17)
p out17[0].call(10)

ValBoxFwdAtExit.new(2)

out18 = []
ValBoxInstFwdHash.new(2, out18)
p out18[0][10]

out19 = []
ValBoxInstFwdHashAnon.new(2, out19)
p out19[0][10]
