r = nil..nil
p r.cover?("a".."z")
p r.cover?("a"..)
p (nil..nil).cover?("a"..."z")
p (nil..nil).cover?(1..2)
p (nil..nil).cover?(1.0..2.0)
p (nil..nil).cover?("z".."a")
p (nil..nil).cover?(3..2)
p (nil..nil).cover?(:a..:z)
