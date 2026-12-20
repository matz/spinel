# A Class.new evaluated more than once whose block defines a method under a
# condition with an `else` arm that only has a value (`else 2`, `else [1]`)
# makes a class of its own at each evaluation, as one without the arm does.
def mk = Class.new { if ARGV.empty? then def self.x = 1 else 2 end }
p mk == mk
a = mk
b = mk
p a.singleton_class == b.singleton_class
p a.x, b.x

def mk2 = Class.new do
  if ARGV.size > 5
    :unused
  else
    def y = :y
    [1, :two, nil]
  end
end
c = mk2
d = mk2
p c == d, c.new.y, d.new.y

# a condition of literals alone declares nothing, and runs at each evaluation
LitFlag = []
def make_lit = Class.new { if LitFlag.empty?; 1; else; 2; end; def k = :k }
lit_a = make_lit
LitFlag << 1
lit_b = make_lit
p lit_a.new.k, lit_b.new.k, lit_a == lit_b

# a trailing literal does not make the statements before it declarations
$made_lit = []
def make_trailing = Class.new { def hi = 3; $made_lit << new; nil }
tr_x = make_trailing
tr_y = make_trailing
p tr_x == tr_y, $made_lit.size, tr_x.new.hi

# an empty begin declares nothing: the condition runs again at each evaluation
BegFlag = []
def make_beg = Class.new { if BegFlag.empty?; begin; end; else; 2; end; def k = :k }
beg_a = make_beg
BegFlag << 1
beg_b = make_beg
p beg_a == beg_b, beg_a.new.k, beg_b.new.k

# a rescue clause's exception class is no declaration either
ResFlag = []
def make_res = Class.new { if ResFlag.empty?; begin; rescue StandardError; end; else; 2; end; def r = :r }
res_a = make_res
ResFlag << 1
res_b = make_res
p res_a == res_b, res_a.new.r, res_b.new.r
