# A nested multiple-assignment target whose receiver is a constant path
# under a qualifier that runs code (`namespace()::Sink[0]`) runs the
# qualifier before the right-hand side, as a flat target does.
module NS
  Sink = []
end
$log = []
def namespace = ($log << :ns; NS)
def payload = ($log << :payload; [1, 2])

def fill
  (@x, namespace()::Sink[0]), z = payload(), 0
  [@x, z, $log]
end
p fill
$log = []
o = Object.new
p o.send(:fill), o.instance_variable_get(:@x)

$log = []
def used
  r = ((@x, namespace()::Sink[1]), z = payload(), 0)
  [r, $log]
end
p used

$log = []
def two
  (@a, namespace()::Sink[2]), q = payload(), 0; (@b, namespace()::Sink[3]), w = payload(), 1
  [$log, @a, @b, q, w]
end
p two

$log = []
(@y, namespace()::Sink[4]), v = payload(), 9
p $log, @y, v
p NS::Sink
