# A row a method reads out of its parameter and hands to a block or a Proc
# takes an element of another kind, and the caller's table sees it. Each case
# has a method of its own: a parameter given tables of several kinds is boxed.
def at(table, i) = yield(table[i])
rows = [[1, 2], [3]]
at(rows, 0) { |r| r << "s" }
p rows

def head(table) = yield(table.first)
firsts = [[1, 2], [3]]
head(firsts) { |r| r << "first" }
p firsts

def stored(table) = yield(table[0])
floats = [[1.5], [2.5]]
stored(floats) { |r| r[0] = :sym }
p floats

# held in a local first
def held(table)
  r = table[0]
  yield r, r.size
end
locals = [[1, 2], [3]]
held(locals) { |r, n| r << n.to_s }
p locals

# the block taken as &block, a lambda and a proc
def call_block(table, &block) = block.call(table[0])
blocks = [[1, 2], [3]]
call_block(blocks) { |r| r << "block" }
p blocks

def call_lambda(table, f) = f.call(table[0])
lambdas = [[1, 2], [3]]
call_lambda(lambdas, ->(r) { r << "lambda" })
p lambdas

def call_proc(table, f) = f.call(table[1])
procs = [[1, 2], [3]]
call_proc(procs, proc { |r| r << nil })
p procs

# a table no block gives another kind
def same(table) = yield(table[0])
ints = [[1], [2]]
same(ints) { |r| r << 3 }
p ints

# through a second local, a conditional's arm, and a Hash
def again(table)
  a = table[0]
  b = a
  yield b
end
seconds = [[1, 2], [3]]
again(seconds) { |r| r << "second" }
p seconds

def either(table, i)
  r = i > 5 ? table[1] : table[0]
  yield r
end
arms = [[1, 2], [3]]
either(arms, 0) { |r| r << "arm" }
p arms

kept = [[1, 2], [3]]
row = kept[0]
same_row = row
by_name = { a: same_row }
by_name[:a] << "hash"
p kept
