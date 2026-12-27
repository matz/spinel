# spinel: gc-stress
# value?, has_value? and key walk the Hash: an == that adds a key raises, and the walk ends with a raise or a throw.
class Integer
  def ==(o)
    act = $act
    $act = nil
    act.call if act
    o.equal?(self)
  end
end
$i = { 1 => 7, 2 => 2, 3 => 3 }
$s = { a: 7, b: 2, c: 3 }
$m = { 1 => 7, "k" => "s", 3 => 3 }

def try(act)
  $act = act
  r = begin
    catch(:out) { yield }
  rescue => e
    "#{e.class}: #{e.message}"
  end
  $act = nil
  p r
end

[proc { $i[9] = 1 }, proc { raise "boom" }, proc { throw :out, :thrown }, proc { $i[2] = 5 }, proc { $i.delete(1) }].each do |act|
  try(act) { $i.value?(3) }
  try(act) { $i.has_value?(8) }
  try(act) { $i.key(3) }
  $i[4] = 4
  p $i
end
[proc { $s[:z] = 1 }, proc { raise "boom" }, proc { throw :out, :thrown }, proc { $s.delete(:a) }].each do |act|
  try(act) { $s.value?(3) }
  try(act) { $s.key(3) }
  $s[:d] = 4
  p $s
end
[proc { $m["z"] = 1 }, proc { raise "boom" }, proc { throw :out, :thrown }, proc { $m.delete(1) }].each do |act|
  try(act) { $m.value?(3) }
  try(act) { $m.key(3) }
  $m["d"] = "e"
  p $m
end
