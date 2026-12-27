# A BEGIN runs ahead of the program's own Data.define, so the block of a Data.define in it still runs.
def Data.define(*a) = "own"
BEGIN { p(Data.define(:a) { break 9 }) }
p(Data.define(:a) { break 9 })
