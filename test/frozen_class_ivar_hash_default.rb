# A module-body `@h = Hash.new("")` in a program that freezes a class: the
# frozen check runs before the store, and the Hash keeps its default.
module T
  LOCK = Mutex.new
  @bodies = Hash.new("")
  @counts = Hash.new(0)
  @list = Array.new

  def self.cached(raw)
    hit = ""
    LOCK.synchronize do
      hit = @bodies[raw]
    end
    return hit if hit.bytesize > 0
    gz = raw + "!"
    LOCK.synchronize do
      @bodies[raw] = gz
      @counts[raw] += 1
      @list << raw
    end
    gz
  end

  def self.counts
    [@counts["s"], @counts["x"], @list.size]
  end
end
module Other; end
Other.freeze
p T.cached("s")
p T.cached("s")
p T.counts
