# block_given? inside a proc or lambda literal asks about the block of the
# method the literal is written in, as yield there does: true when that
# method's caller gave a block, at the call and after the method returned.
def in_proc
  pr = proc { block_given? }
  pr.call
end
p [in_proc {}, in_proc]

def in_lambda
  l = lambda { block_given? }
  [l.call, block_given?]
end
p [in_lambda {}, in_lambda]

def in_stabby
  l = -> { iterator? }
  l.call
end
p [in_stabby {}, in_stabby]

def returned
  proc { block_given? }
end
p [returned {}.call, returned.call]

def named(&b)
  pr = proc { block_given? }
  pr.call
end
p [named {}, named]

def reassigned(&b)
  b = proc {}
  pr = proc { block_given? }
  [pr.call, b.nil?]
end
p [reassigned {}, reassigned]

def nested_block
  pr = proc { [1].map { block_given? }[0] }
  pr.call
end
p [nested_block {}, nested_block]

def with_yield
  pr = proc { block_given? ? yield(2) : :none }
  pr.call
end
p [with_yield { |x| x * 3 }, with_yield]

class K
  def run
    pr = proc { block_given? }
    pr.call
  end
end
p [K.new.run {}, K.new.run]

# the block parameter the rewrite adds is no parameter of the program's;
# an anonymous & keeps its reflection entry and still forwards the block
def no_param
  proc { block_given? }
end
p method(:no_param).parameters

def g_fwd
  block_given?
end
def anon(&)
  pr = proc { block_given? }
  [pr.call, g_fwd(&)]
end
p [anon {}, anon]
p method(:anon).parameters

def anon_yield(&)
  pr = proc { yield 5 }
  [pr.call, g_fwd(&)]
end
p anon_yield { |x| x + 1 }
