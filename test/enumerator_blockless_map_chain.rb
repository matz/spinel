# A blockless map, select or reject answers an Enumerator that a call above it
# reads or walks as the receiver does: `.map { }` after it, and `.class`,
# `.size`, `.to_a`; and loop's Enumerator is as large as Infinity.
p [1, 2].each_slice(1).map.class
p [1, 2].map.map { |x| x * 2 }
p [1, 2, 3].select.map { |x| x * 2 }
p (1..3).map.select { |x| x > 1 }
p [1, 2].each_slice(1).map.to_a, [1, 2].each_slice(1).select.size
p [1, 2].map.with_index { |x, i| x * i }
p [3, 1, 2].reject.sort_by { |x| -x }
p loop.size, loop.class
