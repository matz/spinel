# A class named like a builtin in a namespace (Lib::MatchData) does not
# reopen the builtin: a boxed value's splat converts through the builtin's
# own to_a, and the site is not refused.
module Lib
  class MatchData
    def initialize(v)
      @v = v
    end

    def to_a
      [@v]
    end
  end
end

def parts(list)
  out = []
  list.each do |e|
    _, a, b = *e.match(/(\w+)-(\w+)/)
    out << [a, b]
  end
  out
end

p parts(["x-y", :"p-q"])
p Lib::MatchData.new(1).to_a
