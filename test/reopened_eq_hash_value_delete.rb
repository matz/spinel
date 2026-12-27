# spinel: gc-stress
# value?, has_value? and key where the == deletes, clears or stores: the walk goes on with the entries that are left.
class Integer
  def ==(o)
    act = $act
    if act && equal?(1)
      $act = nil
      act.call
    end
    "#{self}".eql?("#{o}")
  end
end

def try
  r = begin
    yield
  rescue => e
    "#{e.class}: #{e.message}"
  end
  $act = nil
  r
end

def hashes
  $h = { "a" => 1, "b" => 2, "c" => 3 }
  $s = { a: 1, b: 2, c: 3 }
  $i = { 10 => 1, 20 => 2, 30 => 3 }
  $m = { 10 => 1, "b" => 2, nil => 3 }
  $v = { "a" => 1, "b" => 2, "c" => "x" }
end

def each_hash(act, w)
  hashes; $act = proc { act.call($h, $h.keys) }; p [try { $h.value?(w) }, $h]
  hashes; $act = proc { act.call($h, $h.keys) }; p try { $h.key(w) }
  hashes; $act = proc { act.call($s, $s.keys) }; p [try { $s.has_value?(w) }, $s]
  hashes; $act = proc { act.call($s, $s.keys) }; p try { $s.key(w) }
  hashes; $act = proc { act.call($i, $i.keys) }; p [try { $i.value?(w) }, $i]
  hashes; $act = proc { act.call($i, $i.keys) }; p try { $i.key(w) }
  hashes; $act = proc { act.call($m, $m.keys) }; p [try { $m.value?(w) }, $m]
  hashes; $act = proc { act.call($m, $m.keys) }; p try { $m.key(w) }
  hashes; $act = proc { act.call($v, $v.keys) }; p [try { $v.value?(w) }, $v]
  hashes; $act = proc { act.call($v, $v.keys) }; p try { $v.key(w) }
end

acts = [
  proc { |h, k| h.delete(k[0]) },
  proc { |h, k| h.delete(k[1]) },
  proc { |h, k| h.delete(k[2]) },
  proc { |h, k| h.delete(k[0]); h.delete(k[1]) },
  proc { |h, _| h.clear },
  proc { |h, k| h[k[0]] = 7 },
  proc { |h, k| h[k[1]] = 3 },
  proc { |h, k| h.delete(k[0]); h[k[2]] = 2 },
  proc { |h, k| h.delete(k[0]); h[k[0]] = 2 },
]
acts.each { |act| [2, 3].each { |w| each_hash(act, w) } }

# The same of a Hash read from an Array of several kinds.
def pick(j) = [{ "a" => 1, "b" => 2 }, { a: 1, b: 2 }, { 10 => 1, "b" => 2 }, 5, nil][j]
5.times do |j|
  h = pick(j)
  $act = proc { h.delete("a"); h.delete(:a); h.delete(10) }
  p try { h.value?(2) }, h
  h = pick(j)
  $act = proc { h.clear }
  p try { h.key(2) }, h
  p try { pick(j)&.has_value?(2) }
end
