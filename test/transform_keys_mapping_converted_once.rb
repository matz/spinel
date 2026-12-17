# transform_keys(mapping) converts the mapping once as the call starts:
# an empty receiver raises the TypeError of a mapping that is no Hash.
def chk
  p yield
rescue TypeError => e
  p e.message
end
chk { {}.transform_keys(nil) }
chk { {}.transform_keys(nil) { 1 } }
chk { {}.transform_keys(5) }
chk { {a: 1}.transform_keys(nil) }
m = {a: :x}
chk { {a: 1, b: 2}.transform_keys(m) }
chk { {a: 1, b: 2}.transform_keys(m) { |k| k.to_s } }
h = {a: 1}
chk { h.transform_keys!(m) }
p h
e = {}
chk { e.transform_keys!(nil) }
class Mp
  def to_hash = {b: :y}
end
chk { {a: 1, b: 2}.transform_keys(Mp.new) }
log = []
def mk(log) = (log << :recv; {a: 1})
def mm(log) = (log << :map; {a: :z})
chk { mk(log).transform_keys(mm(log)) }
p log
@iv = {c: 3}
chk { @iv.transform_keys(m) }
