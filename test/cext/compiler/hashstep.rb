require_relative "hashstep"
def numbers
  {1 => 1, 2 => 2, 3 => 3, 4 => 4, 5 => 5}
end

h = numbers
p HashStep.walk(h) { |n| n.odd? ? HashStep::DROP : HashStep::KEEP }
p h
h = numbers
p HashStep.walk(h) { |n|
  h.delete(n)
  h.delete(4) if n == 2
  HashStep::KEEP
}
p h
h = numbers
p HashStep.walk(h) { |n|
  h.delete(1) if n == 2
  n == 4 ? HashStep::STOP : HashStep::KEEP
}
p h
begin
  HashStep.walk(h) { h[6] = 6; HashStep::KEEP }
rescue RuntimeError => e
  p e.message
end
h[7] = 7
p h

h = numbers
p HashStep.walk(h) { |n|
  if n == 2
    p HashStep.walk(h) { |m| m == 1 || m == 3 ? HashStep::DROP : HashStep::KEEP }
    GC.start
  end
  HashStep::KEEP
}
p h
begin
  HashStep.walk(h) { raise "callback" }
rescue RuntimeError => e
  p e.message
end
h[9] = 9
p h
h = {a: 1, b: 2}.freeze
p HashStep.walk(h) { HashStep::DROP }
p h
