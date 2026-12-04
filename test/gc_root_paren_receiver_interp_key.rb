# A receiver written `(f; Hash.new(0))` is a value the call makes, held
# rooted while the interpolated key beside it allocates (GC stress).
k = :a
p((nil; Hash.new(0))["#{k}"])
p((Object.new; Hash.new(0))["#{k}"])
p((nil; Hash.new("d"))["#{k}"])
x = (nil; Hash.new(0))["#{k}"]
p x
p (nil; Hash.new(0))["#{k}"].to_s
p((nil; Hash.new(1))[:"#{k}"])
