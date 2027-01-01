# Stored and literal Float ranges use the same checks as Comparable#clamp.
r = 1.0...3.0
backwards = 3.0..1.0
def check
  p yield
rescue ArgumentError => e
  p e.message
end
check { 5.clamp(r) }
check { 5.0.clamp(r) }
check { 2.0.clamp(3.0..1.0) }
check { 2.clamp(backwards) }
check { 2.0.clamp(backwards) }
check { 5.clamp(1.0...3.0) }
check { 5.0.clamp(1.0...3.0) }
good = 1.0..3.0
check { Float::NAN.clamp(good) }
check { 2.clamp(good) }
check { 4.clamp(good) }
check { 0.5.clamp(good) }
check { 2.0.clamp(1.0...) }
check { 2.clamp(3..1.0) }
check { 2.0.clamp(3..1.0) }
check { 2.0.clamp(3.0..1) }
check { 2.clamp(3.0..1) }
check { 7.clamp(1.0..3) }
check { 7.0.clamp(1.0..3) }
check { 0.clamp(1..3.0) }
check { 0.0.clamp(1..3.0) }
check { 2.clamp(1.0...) }
check { 2.clamp(..1.0) }
