# --emit-rbs leaves out an ivar whose name RBS cannot spell, a Struct
# member's `@ok?`, and declares the others.
S = Struct.new(:ok?, :count)
s = S.new(true, 1)
p s.ok?, s.count
