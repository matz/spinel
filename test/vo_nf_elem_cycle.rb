# Regression coverage for nf_elem across mutually recursive array-returning
# methods, re-entrant nf_expr/nf_elem cycles, and flat_map next-value arrays.

class HolderA
  def initialize(arr)
    @arr = arr
  end

  def read_all
    @arr.map { |x| x.nil? ? "NIL" : x.upcase }
  end
end

class HolderB
  def initialize(arr)
    @arr = arr
  end

  def read_all
    @arr.map { |x| x.nil? ? "NIL" : x.upcase }
  end
end

def rec_a(n)
  if n > 0
    rec_b(n - 1)
  else
    [nil, "ok"]
  end
end

def rec_b(n)
  if n > 0
    rec_a(n - 1)
  else
    ["b"]
  end
end

p HolderA.new(rec_a(0)).read_all
p HolderB.new(rec_b(1)).read_all

# Re-entrant nf_expr -> nf_elem cycle where b calls a before a's nil arm
def re_a(flag)
  [flag ? re_b(false).first : nil]
end

def re_b(flag)
  [flag ? re_a(false).first : "z"]
end

p re_a(false).map { |x| x.nil? ? "NIL" : x.upcase }
p re_b(true).map { |x| x.nil? ? "NIL" : x.upcase }

# Distinct block params across methods so nf_expr cycle taint cannot hide
# behind shared top-level block param `x`.
def check_re_a
  re_a(false).map { |xa| xa.nil? ? "NIL" : xa.upcase }
end

def check_re_b
  re_b(true).map { |xb| xb.nil? ? "NIL" : xb.upcase }
end

p check_re_a
p check_re_b

# Mutual at(0) cycle where nf_expr NF_BUSY meets re-entrant nf_elem
def at_a(flag)
  [flag ? at_b(false).at(0) : "a"]
end

def at_b(flag)
  [flag ? at_a(false).at(0) : nil]
end

p at_a(true).map { |fa| fa.nil? ? "NIL" : fa.upcase }
p at_b(false).map { |fb| fb.nil? ? "NIL" : fb.upcase }

src = [nil, "x"]
fm = [0, 1].flat_map do |i|
  next src if i == 0
  ["y"]
end
p fm.map { |x| x.nil? ? "NIL" : x.upcase }

# Tainted nil_fact reason: a conditional nil receiver whose other arm triggers
# a depth-capped nf_elem walk must retain its written nil reason for cplan_nil
# rather than collapsing to NFW_OPAQUE.
class TaintBox
  attr_reader :v
  def initialize(v)
    @v = v
  end
end

def tb_c0; [TaintBox.new(42)]; end
def tb_c1; tb_c0; end; def tb_c2; tb_c1; end; def tb_c3; tb_c2; end
def tb_c4; tb_c3; end; def tb_c5; tb_c4; end; def tb_c6; tb_c5; end
def tb_c7; tb_c6; end; def tb_c8; tb_c7; end; def tb_c9; tb_c8; end
def tb_c10; tb_c9; end; def tb_c11; tb_c10; end; def tb_c12; tb_c11; end
def tb_c13; tb_c12; end; def tb_c14; tb_c13; end; def tb_c15; tb_c14; end
def tb_c16; tb_c15; end; def tb_c17; tb_c16; end; def tb_c18; tb_c17; end
def tb_c19; tb_c18; end; def tb_c20; tb_c19; end; def tb_c21; tb_c20; end
def tb_c22; tb_c21; end; def tb_c23; tb_c22; end; def tb_c24; tb_c23; end
def tb_c25; tb_c24; end; def tb_c26; tb_c25; end; def tb_c27; tb_c26; end
def tb_c28; tb_c27; end; def tb_c29; tb_c28; end; def tb_c30; tb_c29; end
def tb_c31; tb_c30; end; def tb_c32; tb_c31; end; def tb_c33; tb_c32; end
def tb_c34; tb_c33; end

def tainted_box_v(flag)
  (begin
    _s = 1
    flag ? tb_c34.at(0) : nil
  end).v
end

begin
  p tainted_box_v(false)
rescue NoMethodError => e
  puts "RESCUED:#{e.class}"
end
p tainted_box_v(true)
