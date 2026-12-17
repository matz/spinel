# The block is ignored, but its expression runs once after all keys.
h = {1 => 2}
p h.slice((puts "key"; 1), &(puts "slice"; nil))
p h.except(*[1], &(puts "except"; nil))
p h.dig(1, &(puts "dig"; nil)) + 3
p h.dig(2, &(puts "missing"; nil))
p h.dig(2, 1, &(puts "path"; nil))
p h.dig(*[1], &(puts "splat"; nil))
strings = {"name" => "value"}
p strings.dig("name", &(GC.start; nil)).size
p strings.dig("other", &(puts "missing string"; nil))
