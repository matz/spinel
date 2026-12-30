# A send that spells find only by its other name, "detect", reaches it where the block may be nil.
def run(r, name, block) = r.send(name, -> { :none }, &block)
blocks = [proc { |x| x }, nil]
[[1], { a: 1 }, [nil, false]].each { |r| p run(r, "detect", blocks[0]) }
