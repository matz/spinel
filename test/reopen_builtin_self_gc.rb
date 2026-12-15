# spinel: gc-stress
# No arguments need staging. The method itself must keep the fresh
# receiver alive until its last use, even across a collection.
class IO
  def closed_after_gc?
    GC.start
    closed?
  end
end

class Time
  def seconds_after_gc
    GC.start
    to_i
  end
end

p File.open(__FILE__).closed_after_gc?
p Time.at(1000).seconds_after_gc
