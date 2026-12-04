# A --rbs signature written for one including class is that class's copy's
# alone: the other includer's copy has its own.
module Echo
  def id(x) = x
end

class Left
  include Echo
end

class Right
  include Echo
end

v = [1.5, "ab"]
p Left.new.id(v[0]), Right.new.id(v[1])
