class NilClass
  def method_missing(name, *args, &blk)
    [:nil_mm, name, args, blk ? blk.call : :no_blk]
  end
end

class Proxy
  def method_missing(name, *args, &blk)
    [:proxy_mm, name, args, blk ? blk.call : :no_blk]
  end
end

class Direct
  def probe(v)
    [:direct, v, block_given? ? yield : :no_blk]
  end
end

def record(log, tag)
  log << tag
  tag
end

def fetch_boxed(i)
  [nil, 5, Proxy.new][i]
end

k = ARGV.size
b = proc { 77 }

# Boxed nil local: literal block, &blk, no block
log = []
x = [nil, 5][k]
p [:boxed_lit, x&.probe(record(log, :a)) { 1 }, log.dup]
p [:boxed_amp, x&.probe(record(log, :b), &b), log.dup]
p [:boxed_none, x&.probe(record(log, :c)), log.dup]

# Boxed local with Proxy and nil: nil returns nil, Proxy calls Proxy#method_missing
log = []
y_nil = [nil, Proxy.new, 5][k]
y_proxy = [nil, Proxy.new, 5][1 - k]
p [:mix_nil_lit, y_nil&.probe(record(log, :d)) { 2 }, log.dup]
p [:mix_nil_amp, y_nil&.probe(record(log, :e), &b), log.dup]
p [:mix_proxy_lit, y_proxy&.probe(record(log, :f)) { 3 }, log.dup]
p [:mix_proxy_amp, y_proxy&.probe(record(log, :g), &b), log.dup]

# Nullable object with defined method beside NilClass#method_missing
log = []
d_nil = [nil, Direct.new][k]
d_obj = [nil, Direct.new][1 - k]
p [:direct_nil, d_nil&.probe(record(log, :h)) { 4 }, log.dup]
p [:direct_obj, d_obj&.probe(record(log, :i)) { 5 }, log.dup]

# Nullable String local
log = []
s_nil = [nil, "hi"][k]
p [:str_nil, s_nil&.probe(record(log, :j)) { 6 }, log.dup]

# Instance variable receiver
log = []
@iv = [nil, Proxy.new, 5][k]
p [:ivar_nil, @iv&.probe(record(log, :k)) { 7 }, log.dup]
@iv = [nil, Proxy.new, 5][1 - k]
p [:ivar_proxy, @iv&.probe(record(log, :l)) { 8 }, log.dup]

# Computed (held) receiver
log = []
p [:held_nil, fetch_boxed(k)&.probe(record(log, :m)) { 9 }, log.dup]
p [:held_proxy, fetch_boxed(2 - k)&.probe(record(log, :n)) { 10 }, log.dup]

# self&.probe inside nil.instance_eval
log = []
p [:ie_nil, nil.instance_eval { self&.probe(record(log, :o)) { 11 } }, log.dup]
p [:ie_proxy, Proxy.new.instance_eval { self&.probe(record(log, :p)) { 12 } }, log.dup]

# Non-nil Integer still raises NoMethodError (args run before dispatch)
log = []
n = [nil, 5][1 - k]
begin
  n&.probe(record(log, :q)) { 13 }
rescue NoMethodError
  p [:int_nomethod, log.dup]
end
