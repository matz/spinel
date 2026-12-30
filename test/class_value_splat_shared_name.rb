# A splat call on a variable that holds a builtin class, by a name instances of
# other builtins have a method of too: the class method's counts are taken for
# the class, the instance method's for an instance.
def try = (yield) rescue "#{$!.class}: #{$!.message}"

def select_on(k, *a) = k.select(*a)
r, w = IO.pipe
w << "x"
p select_on(IO, [r], nil, nil, 0).map(&:size), select_on(IO, nil, nil, nil, 0)
p select_on(Kernel, [r]).map(&:size)
p try { select_on(String, [r]) }, try { select_on(IO) }

# a class or a collection, with a block
def select_any(k, *a, &b) = k.select(*a, &b)
p select_any(IO, [r]).size, select_any([1, 2, 3]) { |x| x > 1 }, select_any({a: 1, b: 2}) { |_, v| v > 1 }
p try { select_any([1], 2) { true } }, try { select_any(5) { true } }

# Time's makers
def now_of(k, *a) = k.now(*a)
p now_of(Time).class, try { now_of(String) }, try { now_of(Comparable) }
def at_of(k, *a) = k.at(*a)
p at_of(Time, 0).to_i, at_of(Time, 1, 500_000).to_f, try { at_of(Time) }, try { at_of(String, 0) }
def utc_of(k, first, *rest) = k.utc(first, *rest)
p utc_of(Time, 2000), utc_of(Time, 2001, 2, 3, 4, 5, 6)
def noted(x) = (puts "args"; x)
def gm_of(k) = k.gm(*noted([2002, 3]))
p gm_of(Time), try { gm_of(File) }

# an Array or the class, each its own counts
def pick(k, *a) = k.at(*a)
p pick([1, 2], 1), pick(Time, 5).to_i, try { pick([1], 2, 3) }
def join_on(k, *a) = k.join(*a)
p join_on(File, "a", "b", "c"), join_on(File), join_on(%w[x y], "-"), join_on([1, 2])
p try { join_on(%w[x], "-", "+") }, try { join_on(5) }
def split_on(k, *a) = k.split(*a)
p split_on(File, "/a/b"), split_on("a,b", ","), split_on("a b")

# an instance alone, beside those classes
def utc_plain(t, *a) = t.utc(*a)
p utc_plain(Time.at(0)), try { utc_plain(Time.at(0), 1) }

# the program's own class method of the name
class Rule
  def self.now(a = 0) = "now #{a}"
end
def rule_now(k, *a) = k.now(*a)
p rule_now(Rule), rule_now(Rule, 7), rule_now(Time).class, try { rule_now(Rule, 1, 2) }
