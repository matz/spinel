# A call or receiver-returning op at the end of a branch in a method body
# (including a version-entry dispatcher's if-chain), an untracked assignment,
# a call argument, or a value-read class body passes its value up out of the
# branch. oa_is_value_ok must not treat it as a discarded statement, or the
# callee / receiver narrows to sp_PtrArray * while the enclosing method or
# consumer stays sp_PolyArray * / boxed (C pointer-type mismatch on return,
# or TypeError when a different class is pushed into the escaped Array).
class Item
  attr_reader :v
  def initialize(v) = @v = v
end

class Other
  def v = 99
end

# 1. Version-entry dispatcher whose arms return [Item.new] vs a poly Array:
#    reopening Sub#visit after a helper calls v.visit creates a versioned
#    entry wrapper (sp_Sub_visit_entry) with an if-chain over Sub#visit and
#    Base#visit.
class Base
  def visit(x) = [x, "b"]
end

class Sub < Base
end

def run_visit(v, x)
  v.visit(x)
end

b = Sub.new
p run_visit(b, 1)

class Sub
  def visit(x) = [Item.new(x)]
end

r1 = run_visit(b, 2)
r1 << Other.new
p r1.map(&:v)

# 2. Method body ending in an if/else branch returning a helper's Array vs poly.
def make_items(n)
  [Item.new(n)]
end

def choose(flag)
  if flag
    make_items(3)
  else
    [1, "a"]
  end
end

r2 = choose(true)
r2 << Other.new
p r2.map(&:v)
p choose(false)

# 3. Branch used as a call argument or assigned to a poly local.
def push_other(v)
  v << Other.new
  v.map(&:v)
end

p push_other(if true then make_items(4) else 1 end)

v3 = if true
  make_items(5)
else
  1
end
v3 << Other.new
p v3.map(&:v)

# 4. Case branch assigned to a poly-array local (oa_classify_value does not
#    descend into CaseNode, so the branch's call must not stay narrowed).
def pick_case(k)
  case k
  when 1
    make_items(6)
  else
    [1, "b"]
  end
end

r4 = pick_case(1)
r4 << Other.new
p r4.map(&:v)
p pick_case(2)

# 5. Receiver-returning op in a branch that escapes through a poly local.
e5 = [Item.new(7)]
v5 = if true
  e5.push(Item.new(8))
else
  1
end
v5 << Other.new
p e5.map(&:v)
