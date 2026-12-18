def build(klass, ...) = klass.new(...)

pr = ->(h, key) { h[key] = key * 3 }
direct = Hash.new(&pr)
p direct.default_proc.equal?(pr)
p direct.default_proc.lambda?
p direct[4], direct.size
h = build(Hash, &pr)
saved = h.default_proc
p saved.equal?(pr)
p h.dup.default_proc.equal?(pr)
h.default_proc = proc { |_, key| -key }
p h[2], saved.call(h, 2), h[2]
h.default = 7
p h.default_proc.nil?, h[3]

begin
  build(Hash, &->(h) { h })
rescue TypeError => e
  p e.message
end
begin
  Hash.new(&->(h, key, extra, *rest) { key })
rescue TypeError => e
  p e.message
end
p Hash.new(&->(h, key = 0) { key })[5]
begin
  h.default_proc = -> { 1 }
rescue TypeError => e
  p e.message
end
p h[4]

def forwarded(read_first, &block)
  original = block if read_first
  h = Hash.new(&block)
  p h.default_proc.equal?(block)
  p h[2]
end
forwarded(false) { |_, k| k }
forwarded(true) { |_, k| k }
forwarded(false, &pr)
forwarded(false, &proc { |_, k| k })
p Hash.new(&lambda { |_, k| k }).default_proc.lambda?

def child(&block)
  copy = block
end

def invoke(&block)
  block.call(1, 2)
  child(&block)
  h = Hash.new(&block)
  p h.default_proc.equal?(block)
end
invoke { |_, k| k }

def child_hash(klass, &block)
  klass.new(&block)
end

def outer_hash(&block)
  h = child_hash(Hash, &block)
  p h.default_proc.equal?(block), h[3]
end
suffix = "!"
outer_hash { |_, key| key.to_s + suffix }
outer_hash(&pr)

def compare(original, &block)
  p original.equal?(block)
end

def read_in_argument(&block)
  compare(block, &block)
end
read_in_argument { 1 }

def capture(&block)
  make = -> { Hash.new(&block) }
  p make.call.default_proc.equal?(block)
end
capture { |_, k| k }

def capture_forward(&block)
  saved = -> { block }
  GC.start
  Hash.new(&saved.call)
end

def capture_outer(&block)
  h = capture_forward(&block)
  p h.default_proc.equal?(block)
end
capture_outer { |_, key| key }
capture_outer(&pr)

def with_default(fn = proc { 3 }, &block)
  value = block
  p value.call(fn.call)
end
with_default { |x| x * 2 }

def passthrough(&block) = Hash.new(&block)
p passthrough(&pr).default_proc.equal?(pr)
p passthrough(&nil).default_proc.nil?
p passthrough { |_, k| k * 2 }[4]
def with_value(&block) = Hash.new(1, &block)
begin
  with_value(&pr)
rescue ArgumentError => error
  p error.message
end
p with_value(&nil).default

def counter
  n = 5
  passthrough { |h, key| n += 1; h[key] = n }
end
counts = counter
GC.start
p counts[2], counts[3], counts[2]

def lambda_return
  h = passthrough(&lambda { |_, key| return key })
  p h[5]
  :after
end
p lambda_return

# A discarded read does not convert the incoming block to a Proc.
def discarded(&block)
  block
  p Hash.new(&block).default_proc.equal?(block)
end
discarded { |_, key| key }

# A known miss can skip the probe, but Ruby still evaluates the key.
def read_key(&block)
  h = {"x" => 1}
  p h[block]
  p Hash.new(&block).default_proc.equal?(block)
end
def query_key(&block)
  h = {"x" => 1}
  h.key?(block)
  p Hash.new(&block).default_proc.equal?(block)
end
read_key { |_, k| k }
query_key { |_, k| k }

# The iterator ignores the result after the block has returned it.
def iterator_result(&block)
  [1].each { block }
  p Hash.new(&block).default_proc.equal?(block)
end
iterator_result { |_, k| k }
