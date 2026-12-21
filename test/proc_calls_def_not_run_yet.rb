# A block, proc or lambda in an instance method calls a top-level method whose
# def has not run yet. The NoMethodError names self, an instance of the class,
# so the block has to carry self along. It did not, and the C did not build.
class K
  def direct(q) = q ? late(1) : nil

  def each_block(q)
    [1].map { |x| q ? late(x) : nil }
  end

  def in_proc(q)
    pr = proc { |x| q ? late(x) : nil }
    pr.call(1)
  end

  def in_lambda(q) = -> { q ? late(1) : nil }.call

  def nested(q)
    outer = proc { |x| proc { q ? late(x) : nil }.call }
    outer.call(1)
  end

  def default_arg(q)
    l = lambda { |x = (q ? late(1) : nil)| x }
    l.call
  end

  def self.on_class(q)
    pr = proc { |x| q ? late(x) : nil }
    pr.call(1)
  end
end

def try
  p yield
rescue NoMethodError => e
  puts e.message
  puts e.receiver.class
end

def all
  k = K.new
  try { k.direct(true) }
  try { k.each_block(true) }
  try { k.in_proc(true) }
  try { k.in_lambda(true) }
  try { k.nested(true) }
  try { k.default_arg(true) }
  try { K.on_class(true) }
end

all

def late(x) = x + 1

all
