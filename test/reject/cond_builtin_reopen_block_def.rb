# A reopened builtin class's def under a condition the run decides, of a
# name the builtin answers, taking a block: the builtin answers where the
# branch did not run, which the entry cannot pass the block on to.
if ARGV.size < 100
  class Integer
    def times(*a, &b) = [a, b&.call]
  end
end
p 3.times { :b }
