def read(x:, y: 2, z: 3) = [x, y, z]
def extra(x:, **rest) = [x, rest]
def required(x:, y:, z:) = [x, y, z]

p read(z: 1, x: nil, y: false)
p read(**{x: 1})
p extra(**{"x" => 2, x: nil, 3 => 4})
p required(z: nil, y: false, x: 0)
begin
  required(y: 2)
rescue ArgumentError => e
  puts e.message
end
begin
  read(x: 1, other: 2, another: 3)
rescue ArgumentError => e
  puts e.message
end

# a name that starts with _ can be declared twice, and one key fills both
def collect(_: 1, _: 2, **rest) = rest
def collect_required(_:, _:, k: 0, **rest) = [k, rest]
p collect(_: 3, other: 4), collect(_: 3), collect(other: 4), collect(_: 3, a: 1, b: 2)
p collect_required(_: 3, other: 4), collect_required(_: 3, k: 5, other: 4)
